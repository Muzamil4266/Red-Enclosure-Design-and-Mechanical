"""self_test.py - Red Enclosure  --self-test

Installed app (cmd):
    start /wait "" "%LOCALAPPDATA%\\Programs\\Red Enclosure\\Red Enclosure.exe" --self-test
    type "%LOCALAPPDATA%\\Red Enclosure\\self_test_report.txt"
From source:   python main.py --self-test
Exit code 0 = everything passed, 1 = at least one FAIL.
"""
import importlib
import os
import subprocess
import sys
import tempfile
import time
import traceback

import app_paths

# every app module that is bundled (analyze_project / check_library are command-line scripts and are not imported)
MODULES = [
    "apk_virus_checker", "aria2_downloader", "audio_to_text", "audio_utils",
    "audio_workers", "canvas_graphics_geometry", "canvas_graphics_rendering",
    "canvas_mouse_events", "canvas_mouse_utils", "canvas_tools_controller", "canvas_tools_zoom_text",
    "canvas_ui_setup", "canvas_ui_setup_controls", "components_data", "config",
    "dependency_installer", "history", "insert_picture", "more_tools_menu",
    "ocr_gallery", "ocr_image_extractor", "ocr_imaging", "ocr_pdf_maker", "ocr_scan_editor", "ocr_support",
    "ocr_workers", "paddle_ocr", "pdf_duplicate_cleaner", "pdf_locker", "pdf_split_worker", "pdf_text_extractor",
    "phone_diag_adb", "phone_diag_analysis", "phone_diag_parsers", "phone_diag_sections", "phone_diag_touch",
    "phone_diagnostics", "realistic_eye",
    "scrcpy_mirror_stream", "scrcpy_mirror_ui", "scrcpy_mirror_win32", "scrcpy_tools",
    "screen_recorder", "serialization_core", "serialization_projects", "settings", "settings_logic",
    "settings_schema", "sidebar_actions", "sidebar_ui", "table_tool", "visual_dup_engine",
    "visual_duplicate_cleaner", "visual_duplicate_ui",
]

# (import name, pip name) - every third-party package the app really imports
PACKAGES = [
    ("PIL", "Pillow"), ("numpy", "numpy"), ("cv2", "opencv-python"), ("customtkinter", "customtkinter"),
    ("onnxruntime", "onnxruntime"), ("faster_whisper", "faster-whisper"), ("ctranslate2", "ctranslate2"),
    ("av", "av"), ("fitz", "PyMuPDF"), ("pygame", "pygame"),
    ("moderngl", "moderngl"), ("send2trash", "Send2Trash"), ("tqdm", "tqdm"),
    ("huggingface_hub", "huggingface-hub"),
]

# files that must be inside the program folder (relative to the bundle)
BUNDLED_FILES = [
    ("platform-tools", "adb.exe"), ("components.db",), ("realistic_eye.py",), ("app_icon.ico",),
]
NATIVE_FILES = [("native_bins", "ocr_engine.dll"), ("native_bins", "onnxruntime.dll"),
                ("ocr_models", "det.onnx"), ("ocr_models", "rec.onnx"), ("ocr_models", "keys.txt")]


class Report:
    def __init__(self):
        self.lines, self.fail, self.warned = [], 0, 0

    def _add(self, tag, msg):
        line = f"[{tag}] {msg}"
        self.lines.append(line)
        try:
            if sys.stdout is not None:
                print(line, flush=True)
        except Exception:
            pass

    def ok(self, msg):
        self._add("PASS", msg)

    def bad(self, msg):
        self.fail += 1
        self._add("FAIL", msg)

    def warn(self, msg):
        self.warned += 1
        self._add("WARN", msg)

    def info(self, msg):
        self._add("INFO", msg)


def _last(e):
    return (str(e).strip().splitlines() or [type(e).__name__])[-1][:200]


def guard(rep, name, fn, *a):
    """one broken check never stops the others"""
    try:
        fn(rep, *a)
    except Exception as e:
        rep.bad(f"{name} crashed: {type(e).__name__}: {_last(e)}")
        for ln in traceback.format_exc().splitlines()[-4:]:
            rep.info("    " + ln)


def check_env(rep):
    rep.info(f"Python {sys.version.split()[0]} | frozen={bool(getattr(sys, 'frozen', False))}")
    rep.info(f"program folder: {app_paths.bundle_dir()}")
    rep.info(f"user data     : {app_paths.user_dir()}")
    probe = app_paths.user_path(".write_test")
    with open(probe, "w") as f:
        f.write("x")
    os.remove(probe)
    rep.ok("user data folder is writable")


def check_modules(rep):
    bad = 0
    for name in MODULES:
        try:
            importlib.import_module(name)
        except Exception as e:
            bad += 1
            rep.bad(f"module {name}: {type(e).__name__}: {_last(e)}")
    if not bad:
        rep.ok(f"all {len(MODULES)} app modules import")


def check_packages(rep):
    bad = 0
    for imp, pip in PACKAGES:
        try:
            importlib.import_module(imp)
        except Exception as e:
            bad += 1
            rep.bad(f"package {imp} ({pip}): {_last(e)}")
    if not bad:
        rep.ok(f"all {len(PACKAGES)} third-party packages import")


def check_files(rep):
    miss = [os.path.join(*p) for p in BUNDLED_FILES if not os.path.exists(app_paths.resource_path(*p))]
    if miss:
        for m in miss:
            rep.bad(f"bundled file missing: {m}")
    else:
        rep.ok("platform-tools, components.db, realistic_eye, icon are bundled")
    for big in ("large-v3-turbo", "distil-large-v3"):
        if os.path.exists(app_paths.resource_path("models", big)):
            rep.warn(f"models\\{big} is inside the program folder (it should not be bundled)")
    nat_missing = [os.path.join(*p) for p in NATIVE_FILES if not os.path.exists(app_paths.resource_path(*p))]
    if not nat_missing:
        rep.ok("native OCR engine files are bundled (ocr_engine.dll, onnxruntime.dll, det/rec/keys)")
    else:
        rep.warn("native OCR files missing: " + ", ".join(nat_missing))


def check_db(rep):
    from components_data import EMBEDDED_COMPONENTS
    n = len(EMBEDDED_COMPONENTS)
    if n > 0:
        rep.ok(f"component library has {n} components (db: {app_paths.user_path('components.db')})")
    else:
        rep.bad("component library is EMPTY")


def check_scrcpy(rep):
    import scrcpy_tools as st
    t = st.find_tools()
    for kind in ("scrcpy", "adb"):
        if t.get(kind):
            rep.ok(f"{kind} found: {t[kind][0]}")
        else:
            rep.bad(f"{kind} not found")


def check_whisper(rep):
    """no Whisper model is bundled: the user downloads one inside the app. Only the engine is checked."""
    from faster_whisper import WhisperModel  # noqa: F401
    import ctranslate2
    rep.ok(f"Whisper engine imports (ctranslate2 {ctranslate2.__version__}); models are downloaded by the user in the app")


def check_ocr(rep):
    import ocr_workers as W
    from ocr_support import _bench_image
    t = time.perf_counter()
    eng, _ = W._build_ocr()
    if not isinstance(eng, W._NativeOCR):
        rep.bad("OCR engine is not the native engine")
    rep.info(f"OCR engine: native (ocr_engine.dll), ready in {time.perf_counter() - t:.1f}s")
    t = time.perf_counter()
    res = eng.predict(_bench_image().resize((900, 1200)))
    lines = res[0]["rec_texts"] if res else []
    text = " ".join(lines).lower()
    if len(lines) >= 5 and ("beggar" in text or "dhoti" in text or "afternoon" in text):
        rep.ok(f"OCR reads a test page: {len(lines)} lines in {time.perf_counter() - t:.1f}s")
    else:
        rep.bad(f"OCR test page not read correctly ({len(lines)} lines): {text[:80]!r}")


def check_subprocess(rep):
    """tools such as Realistic Eye start  [sys.executable, script.py]  - must run the script, not a 2nd app"""
    d = tempfile.mkdtemp(prefix="re_selftest_")
    out = os.path.join(d, "out.txt")
    script = os.path.join(d, "tiny.py")
    with open(script, "w") as f:
        f.write(f"open({out!r}, 'w').write('ok')\n")
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    subprocess.run([sys.executable, script], timeout=120, creationflags=flags)
    if os.path.isfile(out) and open(out).read() == "ok":
        rep.ok("sub-process script launch works (Realistic Eye / video editor style)")
    else:
        rep.bad("sub-process script launch did NOT run the script")


def check_ui(rep, app_class):
    app = app_class()
    try:
        app.update()
        labels = [lbl for lbl, _ in app._more_tools_items()]
        gone = [l for l in labels if "stitch" in l.lower() or "pcb" in l.lower()]
        if gone:
            rep.bad("removed features still in More Tools: " + "; ".join(gone))
        else:
            rep.ok(f"main window opens; More Tools lists {len(labels)} tools, none of the removed ones")
        for name in ("open_mirroring", "open_phone_diagnostics", "open_audio_transcriber", "open_real_eye",
                     "open_paddle_ocr", "open_pdf_locker"):
            if not callable(getattr(app, name, None)):
                rep.bad(f"menu handler missing: {name}")
    finally:
        try:
            app.on_app_close()
        except Exception:
            try:
                app.destroy()
            except Exception:
                pass


def run(app_class=None):
    rep = Report()
    t0 = time.perf_counter()
    guard(rep, "environment", check_env)
    guard(rep, "app modules", check_modules)
    guard(rep, "packages", check_packages)
    guard(rep, "bundled files", check_files)
    guard(rep, "component db", check_db)
    guard(rep, "scrcpy/adb", check_scrcpy)
    guard(rep, "whisper", check_whisper)
    guard(rep, "ocr", check_ocr)
    guard(rep, "sub-process", check_subprocess)
    if app_class is not None:
        guard(rep, "main window", check_ui, app_class)
    verdict = "PASS" if rep.fail == 0 else "FAIL"
    rep.info(f"{verdict}: {rep.fail} failure(s), {rep.warned} warning(s), {time.perf_counter() - t0:.0f}s")
    try:
        with open(app_paths.user_path("self_test_report.txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(rep.lines) + "\n")
    except Exception:
        pass
    return 0 if rep.fail == 0 else 1
