"""check_bundle.py - run after PyInstaller, before Inno Setup (build_installer.bat does it).
Checks dist\\Red Enclosure: every file the offline app NEEDS is inside, nothing UNNEEDED is inside.
Exit 1 = build must stop. Prints the biggest folders so you can see where the size goes."""
import os
import sys

ROOT = os.path.join("dist", "Red Enclosure")
INT = os.path.join(ROOT, "_internal")

REQUIRED = [
    ("Red Enclosure.exe",), ("_internal", "platform-tools", "adb.exe"),
    ("_internal", "components.db"), ("_internal", "realistic_eye.py"),
    ("_internal", "app_icon.ico"), ("_internal", "settings.json"),
    ("_internal", "audio_to_text_models.json"), ("_internal", "audio_to_text_settings.json"),
    ("_internal", "native_bins", "ocr_engine.dll"), ("_internal", "native_bins", "onnxruntime.dll"),
    ("_internal", "ocr_models", "det.onnx"), ("_internal", "ocr_models", "rec.onnx"),
    ("_internal", "ocr_models", "keys.txt"),
]
# top-level package folders in _internal that must NOT be there
FORBIDDEN_DIRS = ["paddle", "paddleocr", "paddlex", "torch", "torchvision", "torchaudio", "scipy", "imagehash",
                  "pandas", "matplotlib", "sklearn", "sympy", "PyQt5", "PyQt6", "PySide6", "pyarrow", "polars",
                  "numba", "llvmlite", "open3d", "panda3d", "catboost", "mediapipe", "pypdf", "IPython", "pytest"]
FORBIDDEN_PATHS = [("models",), ("ffmpeg_bin",), ("pygame", "examples"),
                   ("pygame", "tests"), ("numpy", "tests")]
FORBIDDEN_FILES = ["ffmpeg.exe", "ffprobe.exe", "gui.py", "emotion_model.onnx", "haarcascade_eye.xml", "haarcascade_frontalface_default.xml",
                   "pipe_simulation.py", "pipe_sim_engine.py", "live_emotion_detector.py"]


def size(path):
    t = 0
    for dp, _, fs in os.walk(path):
        for f in fs:
            try:
                t += os.path.getsize(os.path.join(dp, f))
            except OSError:
                pass
    return t


def main():
    if not os.path.isdir(INT):
        print("FAIL: dist\\Red Enclosure\\_internal not found. Run PyInstaller first.")
        return 1
    bad = 0
    for p in REQUIRED:
        if not os.path.exists(os.path.join(ROOT, *p)):
            print("MISSING (needed):", os.path.join(*p))
            bad += 1
    if not any(f.lower().startswith("scrcpy-server") for _, _, fs in os.walk(os.path.join(INT, "scrcpy_tools")) for f in fs):
        print("MISSING (needed): scrcpy_tools ... scrcpy-server")
        bad += 1
    for d in FORBIDDEN_DIRS:
        if os.path.isdir(os.path.join(INT, d)):
            print("UNNEEDED folder inside:", d)
            bad += 1
    for p in FORBIDDEN_PATHS:
        if os.path.exists(os.path.join(INT, *p)):
            print("UNNEEDED inside:", os.path.join(*p))
            bad += 1
    for dp, _, fs in os.walk(INT):
        for f in fs:
            if f in FORBIDDEN_FILES:
                print("UNNEEDED file inside:", os.path.join(dp, f))
                bad += 1
    print("\nBiggest folders in _internal:")
    rows = []
    for n in os.listdir(INT):
        p = os.path.join(INT, n)
        rows.append((size(p) if os.path.isdir(p) else os.path.getsize(p), n))
    for s, n in sorted(rows, reverse=True)[:15]:
        print(f"  {s / 1048576:8.1f} MB  {n}")
    print(f"\nTotal: {sum(r[0] for r in rows) / 1048576:.0f} MB")
    print("BUNDLE CHECK FAILED" if bad else "BUNDLE CHECK PASSED: all needed files in, no unneeded packages")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
