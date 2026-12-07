"""
Red Enclosure
Self-installer / self-registering module (with live installer window).

Only active when running as a frozen PyInstaller EXE.
Running as plain .py script bypasses everything.
"""
import os
import sys
import shutil
import subprocess
import tempfile
import ctypes
import threading
import time

APP_NAME = "Red Enclosure"
APP_VERSION = "1.0.0"
PUBLISHER = "Muzamil Khan"
EXE_NAME = "Red Enclosure.exe"
UNINSTALL_PS1 = "uninstall.ps1"
UNINSTALL_KEY = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\RedEnclosure"

DATA_FILES = [
    "components.db",
    "settings.json",
    "audio_to_text_models.json",
    "audio_to_text_settings.json",
]
DATA_DIRS = [
    "saved_projects",
    "models",
    "platform-tools",
    "scrcpy_tools",
]

CREATE_NO_WINDOW = 0x08000000
DETACHED_PROCESS = 0x00000008
CREATE_NEW_PROCESS_GROUP = 0x00000200

CHUNK = 4 * 1024 * 1024

# installer window colours
BG = "#0f1115"
CARD = "#1b1e27"
RED = "#e74c3c"
TROUGH = "#2a2e39"
TXT = "#f2f3f5"
SUB = "#9aa0ad"


# ----------------------------------------------------------------------------
# Helpers
# ----------------------------------------------------------------------------
def _is_frozen():
    return bool(getattr(sys, "frozen", False))


def close_splash():
    """Close the PyInstaller splash screen (safe no-op if there is none)."""
    try:
        import pyi_splash
        pyi_splash.close()
    except Exception:
        pass


def _install_dir():
    base = os.environ.get("LOCALAPPDATA") or os.path.join(
        os.path.expanduser("~"), "AppData", "Local"
    )
    return os.path.join(base, "Programs", APP_NAME)


def _installed_exe():
    return os.path.join(_install_dir(), EXE_NAME)


def _norm(path):
    return os.path.normcase(os.path.normpath(os.path.realpath(path)))


def _msgbox(text, title=APP_NAME, flags=0x40):
    try:
        ctypes.windll.user32.MessageBoxW(0, text, title, flags)
    except Exception:
        pass


def _desktop_dir():
    try:
        import winreg
        with winreg.OpenKey(
            winreg.HKEY_CURRENT_USER,
            r"Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders",
        ) as key:
            value, _ = winreg.QueryValueEx(key, "Desktop")
            value = os.path.expandvars(value)
            if value and os.path.isdir(value):
                return value
    except Exception:
        pass
    return os.path.join(os.path.expanduser("~"), "Desktop")


def _start_menu_dir():
    appdata = os.environ.get("APPDATA") or os.path.join(
        os.path.expanduser("~"), "AppData", "Roaming"
    )
    return os.path.join(appdata, "Microsoft", "Windows", "Start Menu", "Programs")


def _shortcut_paths():
    return [
        os.path.join(_start_menu_dir(), APP_NAME + ".lnk"),
        os.path.join(_desktop_dir(), APP_NAME + ".lnk"),
    ]


def _ps_quote(text):
    return text.replace("'", "''")


def _create_shortcut(lnk_path, target, working_dir):
    try:
        os.makedirs(os.path.dirname(lnk_path), exist_ok=True)
    except Exception:
        pass
    ps = (
        "$s=(New-Object -ComObject WScript.Shell).CreateShortcut('{lnk}');"
        "$s.TargetPath='{exe}';"
        "$s.WorkingDirectory='{wd}';"
        "$s.IconLocation='{exe},0';"
        "$s.Description='{name}';"
        "$s.Save()"
    ).format(
        lnk=_ps_quote(lnk_path),
        exe=_ps_quote(target),
        wd=_ps_quote(working_dir),
        name=_ps_quote(APP_NAME),
    )
    try:
        subprocess.run(
            [
                "powershell.exe",
                "-NoProfile",
                "-NonInteractive",
                "-ExecutionPolicy", "Bypass",
                "-Command", ps,
            ],
            creationflags=CREATE_NO_WINDOW,
            timeout=45,
            check=False,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
    except Exception:
        pass


def _create_all_shortcuts(exe, install_dir):
    for lnk in _shortcut_paths():
        _create_shortcut(lnk, exe, install_dir)


def _registry_key_exists():
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, UNINSTALL_KEY):
            return True
    except Exception:
        return False


def _uninstall_command(install_dir):
    ps1 = os.path.join(install_dir, UNINSTALL_PS1)
    return (
        'powershell.exe -NoProfile -ExecutionPolicy Bypass '
        '-WindowStyle Hidden -File "{}"'.format(ps1)
    )


def _write_uninstall_script(install_dir):
    """Small PowerShell uninstaller. Starts instantly (no big EXE unpack)."""
    user_data = DATA_FILES + ["saved_projects", "models"]  # kept if user says "No, keep my data"
    keep = ", ".join("'{}'".format(n) for n in user_data)
    script = r"""$ErrorActionPreference = 'SilentlyContinue'
Add-Type -AssemblyName System.Windows.Forms
$app  = '__APP__'
$dir  = '__DIR__'
$key  = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\RedEnclosure'
$lnks = @('__LNK1__', '__LNK2__')
$keep = @(__KEEP__)

$r = [System.Windows.Forms.MessageBox]::Show("Uninstall $app from this PC?", "$app Uninstall", 'YesNo', 'Question')
if ($r -ne 'Yes') { exit 0 }

$d = [System.Windows.Forms.MessageBox]::Show("Also delete your data (saved projects, components, settings, models)?`n`nYes = delete everything`nNo = keep your data in:`n$dir", "$app Uninstall", 'YesNo', 'Warning')

# close the app politely, then force
$procs = Get-Process | Where-Object { $_.ProcessName -eq $app }
foreach ($p in $procs) { [void]$p.CloseMainWindow() }
Start-Sleep -Seconds 4
Get-Process | Where-Object { $_.ProcessName -eq $app } | Stop-Process -Force
Start-Sleep -Seconds 2

foreach ($l in $lnks) { Remove-Item -LiteralPath $l -Force }
Remove-Item -LiteralPath $key -Recurse -Force

for ($i = 0; $i -lt 6; $i++) {
    if (-not (Test-Path -LiteralPath $dir)) { break }
    if ($d -eq 'Yes') {
        Remove-Item -LiteralPath $dir -Recurse -Force
    } else {
        Get-ChildItem -LiteralPath $dir -Force | Where-Object { $keep -notcontains $_.Name } | Remove-Item -Recurse -Force
    }
    Start-Sleep -Seconds 2
}

if ($d -eq 'Yes') { $msg = "$app has been uninstalled." } else { $msg = "$app has been uninstalled.`nYour data was kept in:`n$dir" }
[void][System.Windows.Forms.MessageBox]::Show($msg, "$app Uninstall", 'OK', 'Information')
"""
    q = _ps_quote
    lnk1, lnk2 = _shortcut_paths()
    script = (script.replace("__APP__", q(APP_NAME)).replace("__DIR__", q(install_dir))
              .replace("__LNK1__", q(lnk1)).replace("__LNK2__", q(lnk2))
              .replace("__KEEP__", keep))
    try:
        with open(os.path.join(install_dir, UNINSTALL_PS1), "w", encoding="utf-8-sig") as f:
            f.write(script)
    except Exception:
        pass


def _register(exe, install_dir):
    try:
        import winreg
        try:
            size_kb = int(os.path.getsize(exe) / 1024)
        except Exception:
            size_kb = 0
        with winreg.CreateKeyEx(
            winreg.HKEY_CURRENT_USER, UNINSTALL_KEY, 0, winreg.KEY_SET_VALUE
        ) as key:
            winreg.SetValueEx(key, "DisplayName", 0, winreg.REG_SZ, APP_NAME)
            winreg.SetValueEx(key, "DisplayVersion", 0, winreg.REG_SZ, APP_VERSION)
            winreg.SetValueEx(key, "Publisher", 0, winreg.REG_SZ, PUBLISHER)
            winreg.SetValueEx(key, "InstallLocation", 0, winreg.REG_SZ, install_dir)
            winreg.SetValueEx(key, "DisplayIcon", 0, winreg.REG_SZ, exe + ",0")
            winreg.SetValueEx(
                key, "UninstallString", 0, winreg.REG_SZ,
                _uninstall_command(install_dir),
            )
            winreg.SetValueEx(key, "NoModify", 0, winreg.REG_DWORD, 1)
            winreg.SetValueEx(key, "NoRepair", 0, winreg.REG_DWORD, 1)
            if size_kb:
                winreg.SetValueEx(key, "EstimatedSize", 0, winreg.REG_DWORD, size_kb)
    except Exception:
        pass


def _launch_installed(exe, install_dir):
    env = os.environ.copy()
    env.pop("_MEIPASS2", None)
    env["PYINSTALLER_RESET_ENVIRONMENT"] = "1"
    subprocess.Popen(
        [exe],
        cwd=install_dir,
        env=env,
        close_fds=True,
        creationflags=DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP,
    )


# ----------------------------------------------------------------------------
# Progress-aware copy
# ----------------------------------------------------------------------------
class _Progress:
    """Shared state: worker thread writes, Tk window reads."""

    def __init__(self):
        self.total = 1
        self.done = 0
        self.status = "Preparing..."
        self.detail = ""
        self.finished = False
        self.ok = False
        self.started = time.time()


def _tree_size(path):
    total = 0
    for root, _dirs, files in os.walk(path):
        for f in files:
            try:
                total += os.path.getsize(os.path.join(root, f))
            except Exception:
                pass
    return total


def _copy_file_progress(src, dst, prog):
    """Chunked copy so the progress bar moves. Raises on failure."""
    with open(src, "rb") as fin, open(dst, "wb") as fout:
        while True:
            buf = fin.read(CHUNK)
            if not buf:
                break
            fout.write(buf)
            prog.done += len(buf)
    try:
        shutil.copystat(src, dst)
    except Exception:
        pass


def _copy_tree_progress(src, dst, prog):
    for root, _dirs, files in os.walk(src):
        rel = os.path.relpath(root, src)
        target_dir = dst if rel == "." else os.path.join(dst, rel)
        try:
            os.makedirs(target_dir, exist_ok=True)
        except Exception:
            continue
        for f in files:
            s = os.path.join(root, f)
            d = os.path.join(target_dir, f)
            prog.detail = f
            try:
                _copy_file_progress(s, d, prog)
            except Exception:
                try:
                    prog.done += os.path.getsize(s)
                except Exception:
                    pass


def _same_file(a, b):
    try:
        return (
            os.path.getsize(a) == os.path.getsize(b)
            and abs(os.path.getmtime(a) - os.path.getmtime(b)) < 2
        )
    except Exception:
        return False


def _data_plan(sources, install_dir):
    """List of (kind, src, dst) for first-install data that is not there yet."""
    plan = []
    for name in DATA_FILES:
        dst = os.path.join(install_dir, name)
        if os.path.exists(dst):
            continue
        for base in sources:
            src = os.path.join(base, name)
            if os.path.isfile(src):
                plan.append(("file", src, dst))
                break
    for name in DATA_DIRS:
        dst = os.path.join(install_dir, name)
        if os.path.exists(dst):
            continue
        for base in sources:
            src = os.path.join(base, name)
            if os.path.isdir(src):
                plan.append(("dir", src, dst))
                break
    return plan


def _install_worker(prog, current_exe, install_dir, installed_exe, first_install, plan):
    """Runs in a background thread. Updates prog; never touches Tk."""
    try:
        # 1. program file
        skip_exe = os.path.isfile(installed_exe) and _same_file(current_exe, installed_exe)
        if skip_exe:
            prog.status = "Program files are already up to date"
            prog.done += os.path.getsize(current_exe)
        else:
            prog.status = "Copying program files..."
            prog.detail = EXE_NAME
            tmp = installed_exe + ".new"
            try:
                _copy_file_progress(current_exe, tmp, prog)
                os.replace(tmp, installed_exe)
            except Exception:
                try:
                    if os.path.exists(tmp):
                        os.remove(tmp)
                except Exception:
                    pass
                if not os.path.isfile(installed_exe):
                    prog.ok = False
                    prog.finished = True
                    return
                # installed EXE is running/locked: keep it, continue
                prog.done = max(prog.done, os.path.getsize(current_exe))

        # 2. first-install data
        for kind, src, dst in plan:
            prog.status = "Copying data: " + os.path.basename(dst)
            if kind == "file":
                prog.detail = os.path.basename(dst)
                try:
                    _copy_file_progress(src, dst, prog)
                except Exception:
                    pass
            else:
                _copy_tree_progress(src, dst, prog)

        # 3. registry
        prog.status = "Registering in Windows Installed apps..."
        prog.detail = ""
        _write_uninstall_script(install_dir)
        _register(installed_exe, install_dir)

        # 4. shortcuts
        prog.status = "Creating Start Menu and Desktop shortcuts..."
        _create_all_shortcuts(installed_exe, install_dir)

        # 5. launch
        prog.status = "Starting Red Enclosure..."
        prog.done = prog.total
        _launch_installed(installed_exe, install_dir)
        prog.ok = True
    except Exception:
        prog.ok = False
    finally:
        prog.finished = True


def _fmt_bytes(n):
    n = float(n)
    for unit in ("B", "KB", "MB", "GB"):
        if n < 1024 or unit == "GB":
            return "{:.0f} {}".format(n, unit) if unit in ("B", "KB") else "{:.1f} {}".format(n, unit)
        n /= 1024.0


def _fmt_time(sec):
    sec = int(max(sec, 0))
    if sec >= 60:
        return "{}m {:02d}s".format(sec // 60, sec % 60)
    return "{}s".format(sec)


def _show_installer_window(prog, worker):
    """Dark installer card with live progress. Returns when finished."""
    try:
        import tkinter as tk
        from tkinter import ttk
    except Exception:
        worker()  # no Tk: just install blind
        return

    try:
        root = tk.Tk()
    except Exception:
        worker()
        return

    root.title(APP_NAME + " Setup")
    root.configure(bg=BG)
    root.resizable(False, False)
    w, h = 580, 340
    sw, sh = root.winfo_screenwidth(), root.winfo_screenheight()
    root.geometry("{}x{}+{}+{}".format(w, h, (sw - w) // 2, (sh - h) // 2))
    root.protocol("WM_DELETE_WINDOW", lambda: None)  # no closing mid-install
    try:
        root.attributes("-topmost", True)
    except Exception:
        pass

    ico_path = None
    for base in (getattr(sys, "_MEIPASS", None), os.path.dirname(os.path.abspath(sys.argv[0]))):
        if base and os.path.isfile(os.path.join(base, "app_icon.ico")):
            ico_path = os.path.join(base, "app_icon.ico")
            break
    if ico_path:
        try:
            root.iconbitmap(ico_path)
        except Exception:
            pass

    accent = tk.Frame(root, bg=RED, height=4)
    accent.pack(fill="x", side="top")
    card = tk.Frame(root, bg=CARD)
    card.pack(fill="both", expand=True, padx=14, pady=14)

    head = tk.Frame(card, bg=CARD)
    head.pack(fill="x", padx=22, pady=(20, 6))

    logo_img = None
    if ico_path:
        try:
            from PIL import Image, ImageTk
            ico = Image.open(ico_path)
            frame = ico.ico.getimage((128, 128)).convert("RGBA").resize((72, 72), Image.LANCZOS)
            logo_img = ImageTk.PhotoImage(frame)
        except Exception:
            logo_img = None
    if logo_img is not None:
        lbl = tk.Label(head, image=logo_img, bg=CARD)
        lbl.image = logo_img
        lbl.pack(side="left", padx=(0, 16))

    titles = tk.Frame(head, bg=CARD)
    titles.pack(side="left", fill="x", expand=True)
    tk.Label(titles, text="Installing " + APP_NAME, bg=CARD, fg=TXT,
             font=("Segoe UI", 17, "bold"), anchor="w").pack(fill="x")
    tk.Label(titles, text="Version {}  |  {}".format(APP_VERSION, PUBLISHER), bg=CARD, fg=SUB,
             font=("Segoe UI", 9), anchor="w").pack(fill="x", pady=(2, 0))

    style = ttk.Style(root)
    try:
        style.theme_use("clam")
    except Exception:
        pass
    style.configure(
        "Red.Horizontal.TProgressbar",
        troughcolor=TROUGH, background=RED, bordercolor=TROUGH,
        lightcolor=RED, darkcolor=RED, thickness=20,
    )

    status_var = tk.StringVar(value="Preparing...")
    detail_var = tk.StringVar(value="")
    pct_var = tk.StringVar(value="0%")
    stats_var = tk.StringVar(value="")

    tk.Label(card, textvariable=status_var, bg=CARD, fg=TXT,
             font=("Segoe UI", 11), anchor="w").pack(fill="x", padx=24, pady=(14, 2))
    tk.Label(card, textvariable=detail_var, bg=CARD, fg=SUB,
             font=("Segoe UI", 9), anchor="w").pack(fill="x", padx=24)

    bar = ttk.Progressbar(card, style="Red.Horizontal.TProgressbar",
                          orient="horizontal", mode="determinate", maximum=1000)
    bar.pack(fill="x", padx=24, pady=(14, 6))

    foot = tk.Frame(card, bg=CARD)
    foot.pack(fill="x", padx=24)
    tk.Label(foot, textvariable=pct_var, bg=CARD, fg=RED,
             font=("Segoe UI", 12, "bold")).pack(side="left")
    tk.Label(foot, textvariable=stats_var, bg=CARD, fg=SUB,
             font=("Segoe UI", 9)).pack(side="right")

    tk.Label(card, text="Please wait. This window closes by itself and the app opens.",
             bg=CARD, fg=SUB, font=("Segoe UI", 9)).pack(side="bottom", pady=(0, 14))

    def tick():
        total = max(prog.total, 1)
        done = min(prog.done, total)
        frac = done / float(total)
        bar["value"] = int(frac * 1000)
        pct_var.set("{}%".format(int(frac * 100)))
        status_var.set(prog.status)
        detail_var.set(prog.detail)
        elapsed = max(time.time() - prog.started, 0.001)
        speed = done / elapsed
        if done > 0 and speed > 0 and not prog.finished:
            eta = (total - done) / speed
            stats_var.set("{} / {}   |   {}/s   |   about {} left".format(
                _fmt_bytes(done), _fmt_bytes(total), _fmt_bytes(speed), _fmt_time(eta)))
        else:
            stats_var.set("{} / {}".format(_fmt_bytes(done), _fmt_bytes(total)))
        if prog.finished:
            if prog.ok:
                bar["value"] = 1000
                pct_var.set("100%")
                status_var.set("Done. Opening Red Enclosure...")
            root.after(700, root.destroy)
        else:
            root.after(60, tick)

    t = threading.Thread(target=worker, daemon=True)
    t.start()
    root.after(60, tick)
    root.mainloop()
    t.join(timeout=5)


# ----------------------------------------------------------------------------
# Public API
# ----------------------------------------------------------------------------
def ensure_installed():
    """Call once in __main__, AFTER mp.freeze_support().
    Dev (.py) run: returns immediately, does nothing."""
    if not _is_frozen():
        return
    if any(a.startswith("--multiprocessing") for a in sys.argv[1:]):
        return  # worker process, never install

    if "--uninstall" in sys.argv[1:]:
        close_splash()
        run_uninstall()
        return  # run_uninstall exits; guard only

    install_dir = _install_dir()
    installed_exe = _installed_exe()
    current_exe = os.path.abspath(sys.executable)
    current_dir = os.path.dirname(current_exe)

    # --- Case A: already running from install dir ---
    if _norm(current_dir) == _norm(install_dir):
        try:
            os.chdir(install_dir)
        except Exception:
            pass
        _write_uninstall_script(install_dir)
        _register(installed_exe, install_dir)
        return

    # --- Case B: running from elsewhere -> install / update with live window ---
    try:
        os.makedirs(install_dir, exist_ok=True)
    except Exception:
        return  # cannot create install dir -> just run from here

    first_install = not os.path.isfile(installed_exe)

    plan = []
    if first_install:
        sources = [current_dir]
        meipass = getattr(sys, "_MEIPASS", None)
        if meipass:
            sources.append(meipass)
        plan = _data_plan(sources, install_dir)

    prog = _Progress()
    total = 0
    try:
        total += os.path.getsize(current_exe)
    except Exception:
        pass
    for kind, src, _dst in plan:
        try:
            total += os.path.getsize(src) if kind == "file" else _tree_size(src)
        except Exception:
            pass
    prog.total = max(int(total * 1.02), 1)  # 2% reserve for registry/shortcut steps
    prog.started = time.time()

    def worker():
        _install_worker(prog, current_exe, install_dir, installed_exe, first_install, plan)

    close_splash()  # unpack is done; replace splash with the installer window
    _show_installer_window(prog, worker)

    if prog.ok:
        sys.exit(0)  # installed app was launched from install_dir
    _msgbox("Installation could not finish. Red Enclosure will run from its current location.")
    return


def run_uninstall():
    """Triggered by: "<installed_exe>" --uninstall"""
    install_dir = _install_dir()

    # 1. shortcuts
    for lnk in _shortcut_paths():
        try:
            if os.path.isfile(lnk):
                os.remove(lnk)
        except Exception:
            pass

    # 2. registry key
    try:
        import winreg
        winreg.DeleteKey(winreg.HKEY_CURRENT_USER, UNINSTALL_KEY)
    except Exception:
        pass

    # 3. detached cleanup after this process exits
    safe_cwd = tempfile.gettempdir()
    try:
        os.chdir(safe_cwd)
    except Exception:
        pass
    cleanup = (
        'ping 127.0.0.1 -n 6 >nul & rmdir /s /q "{d}" & '
        'if exist "{d}" (ping 127.0.0.1 -n 6 >nul & rmdir /s /q "{d}")'
    ).format(d=install_dir)
    try:
        subprocess.Popen(
            'cmd.exe /d /s /c "{}"'.format(cleanup),
            cwd=safe_cwd,
            close_fds=True,
            creationflags=CREATE_NO_WINDOW | DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP,
        )
    except Exception:
        pass

    _msgbox("Red Enclosure has been uninstalled.")
    sys.exit(0)
