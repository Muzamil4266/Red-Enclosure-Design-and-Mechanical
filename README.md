# Red Enclosure — Offline Hardware, CAD, Vision & Local AI Desktop Suite

### View 1
![View 1](View1.png)


### Main Workspace
![Main Workspace](Main%20workspace.png)


### View 2
![View 2](view2.png)

### More Tools
![More Tools](More%20Tools.png)

# Red Enclosure

**Offline Hardware, Circuit Canvas, Vision & Local AI Desktop Suite**

Red Enclosure is an offline-first Windows desktop suite combining a 2D hardware/circuit diagramming canvas with a native C++ ONNX OCR engine, local speech-to-text transcription, Android ADB diagnostics, embedded `scrcpy` mirroring, and file/media utilities.

---

## Key Features

### 1. 2D Hardware, Circuit & Diagram Workbench
* **Vector & Freehand Canvas (`main.py`, `canvas_*`):** Draw wires, insulated cables, shapes (boxes, circles, stars, coiled springs), and freehand strokes with smooth anti-aliased rendering and adaptive background grids.
* **Embedded SQLite Component Library (`components_data.py`):** Stores component graphics losslessly in a single portable `components.db` database with deduplication, search filtering, custom component saving, and bulk export.
* **Rich Annotations & Layout (`insert_picture.py`, `table_tool.py`, `canvas_tools_zoom_text.py`):** Insert and crop/rotate raster images, build editable canvas tables, add zoom-aware highlighted text notes, and export workspaces directly to PDF.
* **Project Management (`serialization_projects.py`, `history.py`):** Full undo/redo history stack, automatic background saving, project browser, and safe Recycle Bin deletion (`send2trash`).

### 2. Native C++ Offline OCR & PDF Suite
* **Custom C++ ONNX Engine (`code/native_cpp/ocr_engine/ocr_engine.cpp`):** Exports `ocr_engine.dll` backed by ONNX Runtime, OpenCV, and `stb_image.h` for fast local text detection and recognition without Python OCR framework bloat.
* **Document Scanner & Image Preprocessing (`ocr_imaging.py`, `ocr_scan_editor.py`):** Automatic EXIF orientation correction, interactive 4-point perspective quad cropping, uneven shadow removal, sharpening levels, and scanner color/B&W filters.
* **Batch Extraction & PDF Tools (`paddle_ocr.py`, `pdf_text_extractor.py`, `ocr_pdf_maker.py`, `pdf_locker.py`):**
  * Extract text from batches of images or multi-page PDFs with text reflow.
  * Convert scanned photo sets into multi-page PDFs.
  * Password-encrypt PDF files locally.

### 3. Offline Audio & Video Transcription
* **Local Speech-to-Text (`audio_to_text.py`, `audio_workers.py`, `audio_utils.py`):** Transcribes audio and video files (`PyAV` decoding to 16 kHz mono) using local models with automatic language detection, optional `[hh:mm:ss]` timestamps, trial speed estimation, and crash-safe incremental `.txt` output.

### 4. Android Diagnostics & Live Screen Mirroring
* **Phone Diagnostics (`phone_diagnostics.py`, `phone_diag_*`):** Connects over ADB to inspect device identity, battery health/cycles, display/touch specs, SIM/IMEI info, security status, estimated device age, and run an interactive multi-touch & hardware button test.
* **Embedded `scrcpy` Mirroring (`scrcpy_mirror_ui.py`, `scrcpy_mirror_stream.py`):** Guided 3-step USB/wireless connection wizard and Win32-embedded low-latency device screen streaming.

### 5. Media, File & System Utilities
* **Workspace Screen Recorder (`screen_recorder.py`):** Captures full-screen or workspace recordings with pause/resume controls, live status indicator, and an in-app recording manager/player.
* **Visual & PDF Duplicate Cleaners (`visual_duplicate_ui.py`, `pdf_duplicate_cleaner.py`):** Finds visually identical/near-duplicate images using 64-bit perceptual hashing (`pHash`) plus 16×16 tile pixel signatures, and detects duplicate PDFs via sampled and full-file hashing.
* **aria2 Fast Downloader (`aria2_downloader.py`):** Multi-connection download queue manager with live throughput graphing.
* **Offline APK Virus Checker (`apk_virus_checker.py`):** Inspects Android `.apk` packages offline for suspicious permissions, DEX bytecode patterns, and optional `clamscan` signatures.
* **Realistic Eye (`realistic_eye.py`):** Hardware-accelerated ModernGL/Pygame 3D procedural eye renderer with natural blinking, mouse/saccade gaze tracking, and CLI frame export (`--shot`).

---

## Project Structure

```text
Red-Enclosure/
└── code/
    ├── main.py                         # Main CustomTkinter application & mixin host
    ├── app_paths.py                    # Portable / %LOCALAPPDATA% path & migration helpers
    ├── components_data.py              # SQLite component store (components.db)
    ├── canvas_*.py                     # Canvas rendering, geometry, mouse events, zoom & text
    ├── history.py                      # Undo/redo snapshots & idle autosave
    ├── serialization_*.py              # Project persistence & workspace state
    ├── settings*.py                    # Schema-driven settings & documentation UI
    ├── paddle_ocr.py                   # OCR & PDF suite UI controller
    ├── ocr_imaging.py                  # Quad crop, shadow removal & scanner filters
    ├── ocr_workers.py                  # ctypes bridge to ocr_engine.dll & worker processes
    ├── ocr_scan_editor.py              # Interactive multi-page scan crop/filter editor
    ├── ocr_image_extractor.py          # Batch image-to-text extractor
    ├── pdf_text_extractor.py           # PDF page splitter & OCR text extractor
    ├── ocr_pdf_maker.py                # Scanned images to PDF builder
    ├── pdf_locker.py                   # PDF password encryption tool
    ├── audio_to_text.py                # Offline audio/video transcription UI
    ├── audio_workers.py                # Local model discovery, VAD grouping & transcription
    ├── audio_utils.py                  # PyAV audio decoding & crash-safe TxtWriter
    ├── phone_diagnostics.py            # Android ADB diagnostics & touch test suite
    ├── scrcpy_mirror_*.py              # Embedded scrcpy streaming & connection wizard
    ├── screen_recorder.py              # Workspace screen recorder & player
    ├── visual_duplicate_*.py           # pHash + pixel-signature image deduplicator
    ├── pdf_duplicate_cleaner.py        # Hash-based PDF deduplicator
    ├── aria2_downloader.py             # Multi-connection download manager
    ├── apk_virus_checker.py            # Offline APK permission/DEX/ClamAV scanner
    ├── realistic_eye.py                # ModernGL procedural eye renderer (GUI & CLI)
    ├── dependency_installer.py         # AST-based missing Python package scanner/installer
    ├── self_test.py                    # Automated environment, DLL & UI self-test
    ├── verify_ocr.py                   # Native OCR latency, RAM & accuracy benchmark
    ├── check_bundle.py                 # PyInstaller output & bloat verification script
    ├── build_installer.bat             # PyInstaller + Inno Setup release build script
    └── native_cpp/
        ├── build_ocr_engine.bat        # MSVC CMake build script for ocr_engine.dll
        ├── build_ocr_engine_mingw.bat  # MinGW-w64 build script for ocr_engine.dll
        └── ocr_engine/
            ├── CMakeLists.txt
            ├── ocr_engine.cpp          # Native C++ ONNX Runtime OCR pipeline
            └── stb_image.h             # Single-header image decoder


Getting Started
Prerequisites
OS: Windows 10 / 11 (x64)

Python: 3.10+

Core Python Packages: customtkinter, pillow, numpy, opencv-python, send2trash, av (for audio/video decoding), moderngl & pygame (optional, for Realistic Eye)

Native OCR Engine: Prebuilt ocr_engine.dll + ONNX Runtime libraries in code/native_bins/ and OCR models + keys.txt in code/ocr_models/

Installation & Running from Source
Clone the repository:

Bash
git clone [https://github.com/Muzamil4266/Red-Enclosure-Design-and-Mechanical.git](https://github.com/Muzamil4266/Red-Enclosure-Design-and-Mechanical.git)
cd Red-Enclosure-Design-and-Mechanical/code
Install Python dependencies:

Bash
pip install customtkinter pillow numpy opencv-python send2trash av
(Alternatively, launch the app and use the built-in Dependency Installer tool to scan and install missing packages automatically.)

Run Red Enclosure:

Bash
python main.py
Building the Native C++ OCR Engine (ocr_engine.dll)
To compile the native OCR library from source using CMake (MSVC) or MinGW:

Bash
cd code/native_cpp
build_ocr_engine.bat
# Or for MinGW-w64:
build_ocr_engine_mingw.bat
Verify native OCR load time, per-page latency, peak RAM usage, and character accuracy:

Bash
cd code
python verify_ocr.py
Testing & Packaging
Run full diagnostic self-test:

Bash
python code/main.py --self-test
Standalone Realistic Eye CLI render:

Bash
python code/realistic_eye.py --shot eye_preview.png --size 1100x700 --color blue
Build Windows Installer (PyInstaller + Inno Setup):

Bash
cd code
build_installer.bat
build_installer.bat automatically runs check_bundle.py to verify all required binaries (ocr_engine.dll, scrcpy-server, model files) are present and no bloated unused packages were bundled.
