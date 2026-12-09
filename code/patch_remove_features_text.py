"""Run in the project folder:  python patch_remove_features_text.py
Removes the Pipe Simulation and Live Emotion Detector texts from settings.py (Docs window)
and the old comment in settings_logic.py. Makes .bak backups. Stops with a message if a text is not found."""
import os, re, shutil, sys


def patch(path, edits):
    if not os.path.isfile(path):
        print("MISSING FILE:", path)
        return False
    s = open(path, encoding="utf-8").read()
    for label, pattern, repl, flags in edits:
        new, n = re.subn(pattern, repl, s, count=1, flags=flags)
        if n != 1:
            print(f"NOT FOUND in {path}: {label}  (nothing written)")
            return False
        s = new
    shutil.copy2(path, path + ".bak")
    open(path, "w", encoding="utf-8", newline="").write(s)
    print("patched:", path)
    return True


ok1 = patch("settings.py", [
    ("physics line",
     r"[ \t]*Physics Simulation: A pipe simulation module models elastic water flow mechanics[^\n]*\n(?:[ \t]*\n)?",
     "", 0),
    ("eye + emotion line",
     r"Real Eye Animation and Emotion AI: The suite includes an interactive animated human eye module with realistic blinking controls, alongside a webcam-based AI facial emotion detector that identifies expressions in real time\.",
     "Real Eye Animation: The suite includes an interactive animated human eye module with realistic blinking controls.", 0),
    ("pipe feature card",
     r'[ \t]*\("Pipe Simulation Fun",\n.*?\),\n', "", re.S),
    ("emotion feature card",
     r'[ \t]*\("Live Emotion Detector",\n.*?\),\n', "", re.S),
])
ok2 = patch("settings_logic.py", [
    ("comment", r" \(just before init_pipe_sim\)", "", 0),
])
sys.exit(0 if (ok1 and ok2) else 1)
