"""Run once in project folder:  python patch_paths.py
Applies all app_paths edits. Makes .bak backup of each file. Safe to re-run."""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
if not os.path.isfile(os.path.join(HERE, "app_paths.py")):
    sys.exit("app_paths.py missing in this folder. Copy it first.")

# (file, regex matching the whole line start, replacement line)
EDITS = [
    ("components_data.py", r'^DB_FILE\s*=.*components\.db', 'DB_FILE = app_paths.user_path("components.db")'),
    ("history.py", r'^PROJECTS_DIR\s*=', 'PROJECTS_DIR = app_paths.user_path("saved_projects")'),
    ("serialization_projects.py", r'^PROJECTS_DIR\s*=', 'PROJECTS_DIR = app_paths.user_path("saved_projects")'),
    ("settings_schema.py", r'^SETTINGS_FILE\s*=', 'SETTINGS_FILE = app_paths.user_path("settings.json")'),
    ("screen_recorder.py", r'^RECORDINGS_DIR\s*=', 'RECORDINGS_DIR = app_paths.user_path("recordings")'),
    ("audio_utils.py", r'^APP_DIR\s*=', 'APP_DIR = app_paths.user_dir()'),
]


def read(p):
    with open(p, "r", encoding="utf-8", newline="") as f:
        return f.read()


def write(p, s):
    with open(p, "w", encoding="utf-8", newline="") as f:
        f.write(s)


def add_import(lines):
    if any(l.strip() == "import app_paths" for l in lines):
        return lines
    nl = "\r\n" if lines and lines[0].endswith("\r\n") else "\n"
    for i, l in enumerate(lines):
        if re.match(r'^(import|from)\s', l) and "__future__" not in l:
            lines.insert(i, "import app_paths" + nl)
            return lines
    lines.insert(0, "import app_paths" + nl)
    return lines


def patch(name, fn):
    p = os.path.join(HERE, name)
    if not os.path.isfile(p):
        print("MISSING ", name); return
    src = read(p)
    if name == "audio_workers.py" and 'app_paths.resource_path("models")' in src:
        print("no change", name, "(already patched)"); return
    lines = src.splitlines(keepends=True)
    new_lines, changed = [], False
    for l in lines:
        body = l.rstrip("\r\n")
        eol = l[len(body):]
        out = fn(body)
        if out is not None and eol:
            out = out.replace("\n", eol)
        if out is not None and out != body:
            new_lines.append(out + eol); changed = True
        else:
            new_lines.append(l)
    if not changed:
        print("no change", name, "(already patched or line not found)"); return
    new_lines = add_import(new_lines)
    with open(p + ".bak", "w", encoding="utf-8", newline="") as f:
        f.write(src)
    write(p, "".join(new_lines))
    print("patched  ", name)


for name, rx, rep in EDITS:
    patch(name, lambda b, rx=rx, rep=rep: rep if re.match(rx, b) else None)


def roots(b):
    if "(APP_DIR, 3)]" in b and "resource_path" not in b:
        indent = re.match(r'\s*', b).group(0)
        return indent + '(app_paths.resource_path("models"), 2),\n' + b
    return None

# keep original line endings for the inserted line
def roots_fix(b):
    r = roots(b)
    return r

patch("audio_workers.py", roots_fix)
print("done. Now run build_installer.bat")
