# -*- mode: python ; coding: utf-8 -*-
# ONEDIR build. No splash, no unpack step -> fast start.
import os, json
from PyInstaller.utils.hooks import collect_all

datas = [
    ('platform-tools', 'platform-tools'),
    ('scrcpy_tools', 'scrcpy_tools'),
    ('realistic_eye.py', '.'),
    ('components.db', '.'),                  # seed copy; app uses %LOCALAPPDATA% copy
    ('audio_to_text_models.json', '.'),
    ('audio_to_text_settings.json', '.'),
    ('settings.json', '.'),
    ('app_icon.ico', '.'),
]

# ---- Bundle scrcpy automatically (standalone: nothing needed on the target PC) ----
import glob, shutil

def _find_scrcpy_dir():
    root = globals().get('SPECPATH', os.getcwd())
    tools = os.path.join(root, 'scrcpy_tools')
    def ok(d):
        return (d and os.path.isfile(os.path.join(d, 'scrcpy.exe'))
                and glob.glob(os.path.join(d, 'scrcpy-server*')))
    # 1. already inside project scrcpy_tools (bundled by the line above)
    for p in glob.glob(os.path.join(tools, '**', 'scrcpy.exe'), recursive=True):
        return None
    # 2. path saved in paths.json
    try:
        with open(os.path.join(tools, 'paths.json'), encoding='utf-8') as f:
            d = os.path.dirname(json.load(f).get('scrcpy', ''))
        if ok(d):
            return d
    except Exception:
        pass
    # 3. PATH
    w = shutil.which('scrcpy')
    if w and ok(os.path.dirname(w)):
        return os.path.dirname(w)
    # 4. common places
    home = os.path.expanduser('~')
    loc = os.environ.get('LOCALAPPDATA', '')
    for pat in [os.path.join(loc, 'Microsoft', 'WinGet', 'Packages', '*scrcpy*'),
                os.path.join(loc, 'Microsoft', 'WinGet', 'Packages', '*scrcpy*', '*'),
                os.path.join(home, 'scoop', 'apps', 'scrcpy', 'current'),
                os.path.join(home, 'Downloads', 'scrcpy*'), os.path.join(home, 'Downloads', 'scrcpy*', 'scrcpy*'),
                os.path.join(home, 'Desktop', 'scrcpy*'), os.path.join(home, 'Documents', 'scrcpy*'),
                'C:\\scrcpy*', 'C:\\Program Files\\scrcpy*', 'C:\\Program Files (x86)\\scrcpy*']:
        for d in glob.glob(pat):
            if ok(d):
                return d
    raise SystemExit('\n*** BUILD STOPPED: scrcpy.exe not found. Put the scrcpy folder in scrcpy_tools\\ '
                     'or add it to PATH, then build again. ***\n')

_sc = _find_scrcpy_dir()
if _sc:
    print('Bundling scrcpy from:', _sc)
    datas.append((_sc, 'scrcpy_tools/scrcpy_bundled'))
else:
    print('scrcpy already inside project scrcpy_tools - bundled with it')

binaries = []

# ---- Flatten Local storage files by size (C++ tool, build flatten.cpp first) ----
_flat = os.path.join(globals().get('SPECPATH', os.getcwd()), 'flatten.exe')
if not os.path.isfile(_flat):
    raise SystemExit('\n*** BUILD STOPPED: flatten.exe not found. Build flatten.cpp first. ***\n')
binaries.append((_flat, '.'))

# No ffmpeg and no Whisper model are bundled (Auto Video Editor removed; user downloads Whisper models in the app)

# ---- Native OCR engine only (no PaddleOCR / torch in the build, always) ----
_root = globals().get('SPECPATH', os.getcwd())
for _d in ('native_bins', 'ocr_models'):
    if os.path.isdir(os.path.join(_root, _d)):
        datas.append((os.path.join(_root, _d), _d))
if not (os.path.isfile(os.path.join(_root, 'native_bins', 'ocr_engine.dll'))
        and os.path.isfile(os.path.join(_root, 'native_bins', 'onnxruntime.dll'))
        and os.path.isfile(os.path.join(_root, 'ocr_models', 'det.onnx'))
        and os.path.isfile(os.path.join(_root, 'ocr_models', 'rec.onnx'))
        and os.path.isfile(os.path.join(_root, 'ocr_models', 'keys.txt'))):
    raise SystemExit('\n*** BUILD STOPPED: need native_bins\\ocr_engine.dll, native_bins\\onnxruntime.dll and ocr_models\\det.onnx, rec.onnx, keys.txt ***\n')
# Never imported by any Red Enclosure module (checked with heavy_report.py) -> never ship them
_ALWAYS_EXCLUDE = ['PyQt6', 'PyQt5', 'PySide6', 'open3d', 'panda3d', 'catboost', 'mediapipe', 'sklearn',
                   'matplotlib', 'pandas', 'plotly', 'dash', 'sympy', 'modelscope', 'skimage',
                   'IPython', 'jupyter', 'notebook', 'pytest', 'sqlalchemy',
                   'scipy', 'imagehash']   # imagehash replaced by numpy phash64 in visual_dup_engine.py
# cv2 must STAY (ocr_imaging / recorder / scene engine use it). scipy is gone: phash64 is numpy only.
_EXCLUDES = ['paddle', 'paddlex', 'paddleocr', 'torch', 'torchaudio', 'torchvision', 'pyarrow',
             'polars', '_polars_runtime_32', 'numba', 'llvmlite', 'pypdf']
_EXCLUDES = _EXCLUDES + _ALWAYS_EXCLUDE
hiddenimports = ['tqdm', 'self_test', 'analyze_project', 'apk_virus_checker', 'aria2_downloader', 'audio_to_text', 'audio_utils', 'audio_workers', 'canvas_graphics_geometry', 'canvas_graphics_rendering', 'canvas_mouse_events', 'canvas_mouse_utils', 'canvas_tools_controller', 'canvas_tools_zoom_text', 'canvas_ui_setup', 'canvas_ui_setup_controls', 'check_library', 'components_data', 'config', 'dependency_installer', 'history', 'insert_picture', 'main', 'more_tools_menu', 'ocr_gallery', 'ocr_image_extractor', 'ocr_imaging', 'ocr_pdf_maker', 'ocr_scan_editor', 'ocr_support', 'ocr_workers', 'paddle_ocr', 'pdf_duplicate_cleaner', 'pdf_locker', 'pdf_split_worker', 'pdf_text_extractor', 'phone_diag_adb', 'phone_diag_analysis', 'phone_diag_parsers', 'phone_diag_sections', 'phone_diag_touch', 'phone_diagnostics', 'realistic_eye', 'scrcpy_mirror_stream', 'scrcpy_mirror_ui', 'scrcpy_mirror_win32', 'scrcpy_tools', 'screen_recorder', 'app_paths', 'serialization_core', 'serialization_projects', 'settings', 'settings_logic', 'settings_schema', 'sidebar_actions', 'sidebar_ui', 'table_tool', 'visual_dup_engine', 'visual_duplicate_cleaner', 'visual_duplicate_ui']

for pkg in ['customtkinter', 'faster_whisper', 'ctranslate2',
            'onnxruntime', 'pygame', 'moderngl', 'cv2', 'PIL', 'numpy',
            'fitz']:
    tmp_ret = collect_all(pkg)
    datas += tmp_ret[0]; binaries += tmp_ret[1]; hiddenimports += tmp_ret[2]


a = Analysis(
    ['main.py'],
    pathex=['.'],
    binaries=binaries,
    datas=datas,
    hiddenimports=hiddenimports,
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=_EXCLUDES,
    noarchive=False,
    optimize=0,
)

# Safety net: never ship the big Whisper models, whatever pulled them in.
_BLOCK = ('large-v3-turbo', 'distil-large-v3')
a.datas = [d for d in a.datas if not any(b in d[0].replace('\\', '/') or b in str(d[1]) for b in _BLOCK)]

# Test / example folders of bundled packages are never needed at run time
_PKG_JUNK = ('pygame', 'numpy', 'PIL', 'cv2', 'onnxruntime', 'customtkinter', 'fitz', 'pymupdf', 'moderngl')
def _junk(d):
    p = d[0].replace('\\', '/')
    parts = p.split('/')
    return parts[0] in _PKG_JUNK and ('tests' in parts[1:-1] or 'examples' in parts[1:-1])
_n1 = len(a.datas)
a.datas = [d for d in a.datas if not _junk(d)]
print('Removed', _n1 - len(a.datas), 'test/example files from bundled packages')

# Drop the PyMuPDF layout ONNX models (the app only uses plain fitz)
_n0 = len(a.datas)
a.datas = [d for d in a.datas
           if not ('pymupdf/layout' in d[0].replace('\\', '/').lower() and d[0].lower().endswith('.onnx'))]
print('Removed', _n0 - len(a.datas), 'PyMuPDF layout onnx file(s)')

pyz = PYZ(a.pure)

exe = EXE(
    pyz,
    a.scripts,
    [],
    exclude_binaries=True,      # onedir: binaries go to COLLECT
    name='Red Enclosure',
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    upx=False,
    console=False,
    disable_windowed_traceback=False,
    argv_emulation=False,
    target_arch=None,
    codesign_identity=None,
    entitlements_file=None,
    icon='app_icon.ico',
)

coll = COLLECT(
    exe,
    a.binaries,
    a.datas,
    strip=False,
    upx=False,
    name='Red Enclosure',
)
