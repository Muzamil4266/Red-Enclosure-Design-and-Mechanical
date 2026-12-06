"""Red Enclosure - path helpers.

resource_path(): read-only files bundled with the app (_internal folder).
user_dir():      writable per-user folder %LOCALAPPDATA%\\Red Enclosure
                 (survives updates / reinstalls).
user_path():     file or folder inside user_dir().
"""
import os
import sys
import shutil

APP_NAME = "Red Enclosure"

# seeded into user_dir() on first run if missing
SEED_FILES = [
    "components.db",
    "settings.json",
    "audio_to_text_models.json",
    "audio_to_text_settings.json",
]


def bundle_dir():
    if getattr(sys, "frozen", False):
        return getattr(sys, "_MEIPASS", os.path.dirname(sys.executable))
    return os.path.dirname(os.path.abspath(__file__))


def resource_path(*parts):
    return os.path.join(bundle_dir(), *parts)


def user_dir():
    if getattr(sys, "frozen", False):
        base = os.environ.get("LOCALAPPDATA") or os.path.join(
            os.path.expanduser("~"), "AppData", "Local")
        d = os.path.join(base, APP_NAME)
    else:
        d = os.path.dirname(os.path.abspath(__file__))  # dev run: next to source
    os.makedirs(d, exist_ok=True)
    return d


def user_path(*parts):
    return os.path.join(user_dir(), *parts)


def _migrate_old_data(ud):
    """Old self-installer kept user data next to the EXE. Move it to user_dir() once."""
    if not getattr(sys, "frozen", False):
        return
    old = os.path.dirname(os.path.abspath(sys.executable))
    for name in SEED_FILES:
        s, d = os.path.join(old, name), os.path.join(ud, name)
        if os.path.isfile(s) and not os.path.exists(d):
            try:
                shutil.copy2(s, d)
            except Exception:
                pass
    for sub in ("saved_projects", "models", "converted", "recordings"):
        s, d = os.path.join(old, sub), os.path.join(ud, sub)
        if os.path.isdir(s) and not os.path.exists(d):
            try:
                shutil.move(s, d)
            except Exception:
                pass


def _db_is_empty(path):
    """True if the `components` table has no rows (or the file is unreadable).
    Only that table counts: the `meta` table always has a row, which hid the empty DB before."""
    try:
        import sqlite3
        con = sqlite3.connect(path)
        try:
            return con.execute("SELECT COUNT(*) FROM components").fetchone()[0] == 0
        finally:
            con.close()
    except Exception:
        return True


def seed_user_data():
    """Copy bundled defaults to user_dir() once. Never overwrites."""
    ud = user_dir()
    _migrate_old_data(ud)
    for name in SEED_FILES:
        dst = os.path.join(ud, name)
        src = resource_path(name)
        if not os.path.isfile(src):
            continue
        replace = os.path.exists(dst) and name == "components.db" and _db_is_empty(dst)
        if not os.path.exists(dst) or replace:
            try:
                shutil.copy2(src, dst)
            except Exception:
                pass
    for sub in ("saved_projects", "models"):
        try:
            os.makedirs(os.path.join(ud, sub), exist_ok=True)
        except Exception:
            pass
    return ud
