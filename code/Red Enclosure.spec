# Red Enclosure, PyInstaller 6. Run via python Red_Lean_Build_v3.zip.
# The driver stages only runtime sources and audited assets. No recursive project globs.
import json
from pathlib import Path
from PyInstaller.utils.hooks import collect_data_files, collect_dynamic_libs, copy_metadata

base = Path(SPECPATH)
manifest = json.loads((base/'runtime.json').read_text(encoding='utf-8'))
def uniq(seq):
    return list(dict.fromkeys(seq))

# Keep PyInstaller's standard Tk, OpenCV, pygame, NumPy, Pillow, PyAV and PDF hooks.
# VAD is a small speech segmentation model, separate from the downloaded Whisper weights.
datas = collect_data_files('customtkinter', includes=['assets/**/*'])
datas += collect_data_files('faster_whisper', includes=['assets/*.onnx', 'assets/*.npz'])
for package in ('faster-whisper','ctranslate2','huggingface-hub','tokenizers','onnxruntime','av','tqdm'):
    datas += copy_metadata(package)
binaries = collect_dynamic_libs('ctranslate2') + collect_dynamic_libs('onnxruntime')
hidden = manifest['modules'] + manifest['extensions'] + manifest['packages'] + [
    'glcontext','glcontext.wgl','PIL.ImageGrab','PIL.ImageTk','PIL.ImageOps','PIL.ImageDraw',
    'PIL.ImageEnhance','PIL.ImageFilter','PIL.ImageColor','tkinter.font','sqlite3','_sqlite3',
    'huggingface_hub._snapshot_download','huggingface_hub.file_download','huggingface_hub.utils',
    'faster_whisper.vad','faster_whisper.utils','tokenizers','av','certifi','_json',
    'concurrent.futures','hashlib','copy','ast','base64','json','pathlib','tempfile','pymupdf'
]
excluded = '''
analyze_project check_library check_bundle verify_ocr self_installer screen_recorder
torch torchvision torchaudio tensorflow keras paddle paddleocr paddlex modelscope transformers
onnx onnxruntime.tools onnxruntime.training onnxruntime.quantization onnxruntime.datasets
onnxruntime.backend onnxruntime.transformers scipy pandas sklearn skimage imagehash
matplotlib seaborn plotly dash IPython jupyter notebook pytest sympy numba llvmlite
open3d panda3d catboost mediapipe sqlalchemy pyarrow polars PyQt5 PyQt6 PySide2 PySide6
pygame.tests pygame.examples numpy.tests numpy.f2py numpy.distutils PIL.ImageQt
'''.split()
a = Analysis([str(base/'main.py')], pathex=[str(base)], binaries=uniq(binaries),
             datas=uniq(datas), hiddenimports=uniq(hidden), excludes=excluded,
             hookspath=[], runtime_hooks=[], hooksconfig={}, noarchive=False, optimize=0)

def needed(entry):
    name=entry[0].replace(chr(92),'/').lower()
    parts=name.split('/')
    # Metadata hooks may recurse into caches, even below licenses/.
    # Do not touch a.pure, the PYZ, or standalone sourceless runtime modules.
    if '__pycache__' in parts or (name.endswith(('.pyc','.pyo')) and
            any(x.endswith(('.dist-info','.egg-info')) for x in parts)):
        return False
    # The PyMuPDF data hook also sees its SDK. Retain any runtime libraries.
    if name.startswith(('pymupdf/mupdf-devel/', 'fitz/mupdf-devel/')):
        if not name.endswith(('.dll','.pyd','.manifest')) and not parts[-1].startswith(('license','copying','notice')):
            return False
    # Filter the same build-only suffixes that the independent post-build audit rejects.
    if name.endswith(('.pdb','.obj','.cpp','.a','.lib','.bak','.onnx.data.tmp')):
        return False
    if parts[-1] in ('.ds_store','thumbs.db','desktop.ini'):
        return False
    if parts[0] in ('numpy','pygame','pymupdf','fitz','cv2','onnxruntime','pil','customtkinter'):
        if {'tests','examples','samples','benchmarks'} & set(parts[1:-1]):
            return False
    if name.startswith('pymupdf/layout/') and name.endswith('.onnx'):
        return False
    if name.startswith('cv2/data/haarcascade') and name.endswith('.xml'):
        return False
    # OpenCV processes still images only. Audio/video decoding uses the separate PyAV runtime.
    if parts[-1].startswith('opencv_videoio_ffmpeg') and name.endswith('.dll'):
        return False
    return True

a.binaries=[x for x in a.binaries if needed(x)]
a.datas=[x for x in a.datas if needed(x)]
# Keep complete, prebuilt external tools at their original relative paths. They are
# not Python extension inputs: recursive analysis can duplicate or flatten sibling DLLs.
for rel in manifest['assets']:
    a.datas.append((rel,str(base/rel),'DATA'))
pyz=PYZ(a.pure)
exe=EXE(pyz,a.scripts,[],exclude_binaries=True,name='Red Enclosure',debug=False,
        strip=False,upx=False,console=False,icon=str(base/'app_icon.ico'))
coll=COLLECT(exe,a.binaries,a.datas,strip=False,upx=False,name='Red Enclosure')
