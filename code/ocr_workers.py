"""
ocr_workers.py  (part 3 of 5 of the OCR scanner)

The two background processes: the page scanner (crop + sharpen + filter -> PNGs or a PDF) and the
persistent OCR engine. No tkinter in here, so a worker process starts without loading the GUI.

OCR engine: native only
  ocr_engine.dll (C++ / ONNX Runtime) + det.onnx / rec.onnx / keys.txt   -> small, low RAM
"""
import ctypes
import json
import os
import sys
import time

import app_paths
from ocr_imaging import FINAL_MAX_SIDE, DEFAULT_SHARPEN, GRAY_FILTERS, DET_MAX_SIDE, build_scanned
from ocr_support import PdfWriter, _bench_image


# ----------------------------------------------------------------------------------------------
# Background processes
# ----------------------------------------------------------------------------------------------
def scan_worker_process(jobs, tmp_dir, out_queue, pdf_path=None):
    """STEP A (own process): crop + sharpen + filter every page.
    Text mode: saves each scanned page as PNG.  PDF mode (pdf_path given): writes the pages into a PDF."""
    pdf = None
    try:
        scanned, failed = [], 0
        if pdf_path:
            pdf = PdfWriter(pdf_path)
        for i, job in enumerate(jobs):
            try:
                img = build_scanned(job["path"], job["quad"], job["filter"], job["rot"],
                                    job.get("sharpen", DEFAULT_SHARPEN), FINAL_MAX_SIDE)
                if pdf is not None:
                    pdf.add_image(img, gray=job["filter"] in GRAY_FILTERS)
                else:
                    out = os.path.join(tmp_dir, f"scan_{i:03d}.png")
                    img.save(out)
                    scanned.append((job["path"], out, None))
            except Exception as e:
                failed += 1
                if pdf is None:
                    scanned.append((job["path"], None, str(e)))
            out_queue.put(("scan_progress", i + 1))
        if pdf is not None:
            pdf.close()
            pdf = None
            out_queue.put(("pdf_done", (pdf_path, len(jobs) - failed, failed)))
        else:
            out_queue.put(("scan_done", scanned))
    except Exception as fatal_e:
        if pdf is not None:
            try:
                pdf.f.close()
                os.remove(pdf_path)
            except Exception:
                pass
        out_queue.put(("scan_error", str(fatal_e)))


# ----------------------------------------------------------------------------------------------
# Native engine (ocr_engine.dll through ctypes)
# ----------------------------------------------------------------------------------------------
NATIVE_BIN_SUB = "native_bins"     # folder with ocr_engine.dll + onnxruntime.dll
NATIVE_MODEL_SUB = "ocr_models"    # folder with det.onnx, rec.onnx, keys.txt
_LIB_NAME = "ocr_engine.dll" if os.name == "nt" else "ocr_engine.so"


def _search_dirs(sub, env_name):
    here = os.path.dirname(os.path.abspath(__file__))
    dirs = []
    if os.environ.get(env_name):
        dirs.append(os.environ[env_name])
    dirs += [app_paths.resource_path(sub),            # bundled (_internal)
             app_paths.user_path(sub),                # %LOCALAPPDATA%\Red Enclosure
             os.path.join(here, sub),
             os.path.join(here, "..", sub)]           # source run: code\ next to native_bins\
    return [os.path.normpath(d) for d in dirs]


def _find_native():
    """(bin_dir, det, rec, keys) of the first complete set, or raises RuntimeError saying what is missing."""
    bin_dir = None
    for d in _search_dirs(NATIVE_BIN_SUB, "RE_NATIVE_BIN_DIR"):
        if os.path.isfile(os.path.join(d, _LIB_NAME)):
            bin_dir = d
            break
    if bin_dir is None:
        raise RuntimeError(f"{_LIB_NAME} not found (looked in {NATIVE_BIN_SUB} folders)")
    for d in _search_dirs(NATIVE_MODEL_SUB, "RE_OCR_MODELS_DIR"):
        det, rec, keys = (os.path.join(d, n) for n in ("det.onnx", "rec.onnx", "keys.txt"))
        if os.path.isfile(det) and os.path.isfile(rec) and os.path.isfile(keys):
            return bin_dir, det, rec, keys
    raise RuntimeError(f"OCR models not found: need det.onnx, rec.onnx, keys.txt in a {NATIVE_MODEL_SUB} folder")


class _NativeOCR:
    """predict(path_or_rgb_array) -> [{"rec_texts": [...], "rec_scores": [...], "rec_polys": [...]}]."""

    def __init__(self, bin_dir, det, rec, keys, threads, det_limit):
        self._dll_dir = None
        if os.name == "nt":
            self._dll_dir = os.add_dll_directory(bin_dir)
            # load OUR onnxruntime.dll first: Windows 11 also ships an old one in System32
            ctypes.CDLL(os.path.join(bin_dir, "onnxruntime.dll"))
        lib = ctypes.CDLL(os.path.join(bin_dir, _LIB_NAME))
        lib.ocr_init.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int]
        lib.ocr_init.restype = ctypes.c_int
        lib.ocr_set_options.argtypes = [ctypes.c_int, ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_int]
        lib.ocr_set_options.restype = ctypes.c_int
        lib.ocr_run_image.argtypes = [ctypes.c_char_p]
        lib.ocr_run_image.restype = ctypes.c_void_p
        lib.ocr_run_rgb.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_int]
        lib.ocr_run_rgb.restype = ctypes.c_void_p
        lib.ocr_free_string.argtypes = [ctypes.c_void_p]
        lib.ocr_free_string.restype = None
        lib.ocr_last_error.argtypes = []
        lib.ocr_last_error.restype = ctypes.c_char_p
        lib.ocr_shutdown.argtypes = []
        lib.ocr_shutdown.restype = None
        self.lib = lib
        rc = lib.ocr_init(det.encode("utf-8"), rec.encode("utf-8"), keys.encode("utf-8"), threads)
        if rc != 0:
            raise RuntimeError(f"ocr_init failed ({rc}): {self._err()}")
        lib.ocr_set_options(int(det_limit), 0.0, 0.0, 0.0, 6)   # 0.0 = keep the built-in default

    def _err(self):
        try:
            return (self.lib.ocr_last_error() or b"").decode("utf-8", "replace")
        except Exception:
            return "unknown error"

    def _take(self, ptr):
        if not ptr:
            raise RuntimeError(self._err())
        try:
            raw = ctypes.string_at(ptr).decode("utf-8")
        finally:
            self.lib.ocr_free_string(ptr)
        items = json.loads(raw)                  # [[[x,y]x4, [text, score]], ...]
        return [{"rec_texts": [it[1][0] for it in items],
                 "rec_scores": [it[1][1] for it in items],
                 "rec_polys": [it[0] for it in items]}]

    def predict(self, src):
        if isinstance(src, (str, os.PathLike)):
            return self._take(self.lib.ocr_run_image(os.fspath(src).encode("utf-8")))
        import numpy as np
        arr = np.ascontiguousarray(np.asarray(src)[..., :3], dtype=np.uint8)
        return self._take(self.lib.ocr_run_rgb(arr.tobytes(), int(arr.shape[1]), int(arr.shape[0])))

    def close(self):
        try:
            self.lib.ocr_shutdown()
        except Exception:
            pass


def _build_native():
    bin_dir, det, rec, keys = _find_native()
    threads = max(1, min(os.cpu_count() or 2, 4))
    ocr = _NativeOCR(bin_dir, det, rec, keys, threads, DET_MAX_SIDE)
    page = _bench_image().resize((900, 1200))
    t = time.perf_counter()
    ocr.predict(page)                              # warm-up (first call is always slower)
    return ocr, (time.perf_counter() - t) * 2.5    # a real photo page is ~2.5x heavier than the warm-up page


def _log(msg):
    try:
        print("[OCR] " + msg, file=sys.stderr)
    except Exception:
        pass


def _build_ocr():
    """Returns (ocr, estimated seconds for one real photo page). Native engine only."""
    try:
        res = _build_native()
    except Exception as e:
        raise RuntimeError(f"Native OCR engine failed: {e}")
    _log("native engine (ocr_engine.dll)")
    return res


def ocr_engine_process(task_q, out_q, cancel_val):
    """STEP B (own process): the OCR engine is loaded ONCE here, in the background, as soon as the OCR
    panel opens - so by the time the pages are scanned the model is already ready."""
    try:
        ocr, bench = _build_ocr()
    except Exception as e:
        out_q.put(("engine_error", str(e)))
        return
    out_q.put(("engine_ready", bench))
    while True:
        task = task_q.get()
        if task is None:
            break
        _, rid, scanned = task
        for orig, scan_path, err in scanned:
            if cancel_val.value >= rid:         # user went back / stopped this run
                break
            if scan_path is None:
                text = f"[Error scanning {os.path.basename(orig)}: {err}]"
            else:
                try:
                    result = ocr.predict(scan_path)
                    lines = result[0]["rec_texts"] if result else []
                    text = "\n".join(lines)
                except Exception as e:
                    text = f"[Error reading {os.path.basename(orig)}: {e}]"
            out_q.put(("result", (rid, orig, text)))
        out_q.put(("done", rid))
