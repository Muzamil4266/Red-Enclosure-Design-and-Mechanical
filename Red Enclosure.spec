# -*- mode: python ; coding: utf-8 -*-
# ONEDIR build. No splash, no unpack step -> fast start.
import os, json
from PyInstaller.utils.hooks import collect_all

datas = [
    ('platform-tools', 'platform-tools'),
    ('scrcpy_tools', 'scrcpy_tools'),
    ('models/base', 'models/base'),          # ONLY bundled model
    ('gui.py', '.'),
    ('realistic_eye.py', '.'),
    ('components.db', '.'),                  # seed copy; app uses %LOCALAPPDATA% copy
    ('emotion_model.onnx', '.'),
    ('haarcascade_eye.xml', '.'),
    ('haarcascade_frontalface_default.xml', '.'),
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
hiddenimports = ['analyze_project', 'apk_virus_checker', 'aria2_downloader', 'audio_intelligence_engine', 'audio_to_text', 'audio_utils', 'audio_workers', 'auto_video_editor', 'canvas_graphics_geometry', 'canvas_graphics_rendering', 'canvas_mouse_events', 'canvas_mouse_utils', 'canvas_tools_controller', 'canvas_tools_zoom_text', 'canvas_ui_setup', 'canvas_ui_setup_controls', 'check_library', 'complete_auto_editor', 'components_data', 'config', 'dependency_installer', 'gui', 'history', 'insert_picture', 'live_emotion_detector', 'main', 'more_tools_menu', 'ocr_gallery', 'ocr_image_extractor', 'ocr_imaging', 'ocr_pdf_maker', 'ocr_scan_editor', 'ocr_support', 'ocr_workers', 'paddle_ocr', 'pcb_mapper', 'pcb_stitch', 'pdf_duplicate_cleaner', 'pdf_locker', 'pdf_split_worker', 'pdf_text_extractor', 'phone_diag_adb', 'phone_diag_analysis', 'phone_diag_parsers', 'phone_diag_sections', 'phone_diag_touch', 'phone_diagnostics', 'pipe_sim_engine', 'pipe_simulation', 'realistic_eye', 'rhythm_continuity_engine', 'room_stitcher_2d', 'room_stitcher_core', 'scene_boundary_engine', 'scrcpy_mirror_stream', 'scrcpy_mirror_ui', 'scrcpy_mirror_win32', 'scrcpy_tools', 'screen_recorder', 'app_paths', 'serialization_core', 'serialization_projects', 'settings', 'settings_logic', 'settings_schema', 'sidebar_actions', 'sidebar_ui', 'table_tool', 'video_render_engine', 'visual_dup_engine', 'visual_duplicate_cleaner', 'visual_duplicate_ui']

for pkg in ['customtkinter', 'paddleocr', 'paddlex', 'faster_whisper', 'ctranslate2',
            'onnxruntime', 'pygame', 'moderngl', 'cv2', 'PIL', 'scipy', 'numpy',
            'pypdf', 'fitz']:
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
    excludes=[],
    noarchive=False,
    optimize=0,
)

# Safety net: never ship the big Whisper models, whatever pulled them in.
_BLOCK = ('large-v3-turbo', 'distil-large-v3')
a.datas = [d for d in a.datas if not any(b in d[0].replace('\\', '/') or b in str(d[1]) for b in _BLOCK)]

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
