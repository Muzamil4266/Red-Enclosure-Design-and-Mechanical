# Red Enclosure

**A Windows desktop workspace for planning electronic enclosures, arranging components and drawing wiring layouts.**

Use real component images to sketch where parts will sit, draw cable routes, and add labels or a parts table. Save an editable project for later or export a PDF to share with someone assembling the enclosure.

![Red Enclosure main workspace](Main%20workspace.png)

[First project](#your-first-project) · [Offline use](#what-works-offline) · [Source setup](#run-from-source) · [Build an installer](#build-a-windows-installer) · [Troubleshooting](#troubleshooting)

## Install on Windows

If you have a packaged build, run `Red_Enclosure_Setup.exe` and follow the wizard. Launch **Red Enclosure** from the Start menu or desktop. The installer includes the Python runtime and compiled C++ engines. You do not need a development environment to run it.

For a portable build, keep `Red Enclosure.exe` and its adjacent `_internal` directory together. Copy the entire folder when moving it to another computer.

## Your first project

1. Choose **Start new project** and set a solid, lined or dotted background.
2. Click a component in the sidebar to place it. Use **Import** to add a photo of a part you own.
3. Move, rotate and resize parts to try different arrangements. Use the drawing tools to mark the enclosure outline and sketch wires or cables.
4. Add text for connector names and a table for quantities or assembly notes. Use **Undo** and **Redo** to compare changes.
5. Choose **Move project to centre** to bring the layout back into view. Reopen saved work from **Saved Projects in Folder**.
6. Choose **More Tools → Save Project as PDF** to share a copy. Keep the editable project and its component library together for future revisions.

The canvas is a visual planning tool. Verify physical dimensions, clearances and electrical connections separately before building.

## More Tools

| Tool | What you can do |
| --- | --- |
| Document scanning and OCR | Correct page orientation, improve contrast, extract text from images or scanned PDFs, and turn photos into a PDF. |
| Audio transcription | Convert audio or the audio track of a video into English, Hindi or mixed-language text. |
| Android mirroring and diagnostics | Mirror a phone, inspect device information, estimate device age, and test touch coverage and hardware buttons. |
| Duplicate cleanup | Review groups of similar images or duplicate PDFs and choose which copies to recycle. |
| PDF and component export | Protect a PDF with a password or export component images in their original formats. |
| Other utilities | Run an APK scan, manage downloads, check Python dependencies or open the Real Eye graphics demo. |

<details>
<summary>View the More Tools panel</summary>

![Red Enclosure More Tools panel](More%20Tools.png)

</details>

## What works offline

The design canvas, local project storage, component library, PDF tools and duplicate detection run locally. A complete Windows build also includes the OCR engine and its detection and recognition models.

| Feature | What to prepare before going offline |
| --- | --- |
| Speech transcription | Download the selected Whisper models in the app first. The installer includes the transcription engine and voice detector. Large speech model weights are distributed separately. |
| Android tools | Use the bundled ADB and scrcpy tools. For USB diagnostics, enable USB debugging on the phone and approve the computer. Some devices also require a USB driver. |
| APK scanning | Install ClamAV and update its signature database. Scan results depend on the available signatures. |
| Downloads and package installation | The downloader needs `aria2c` on `PATH`. Fetching remote files, packages, signatures or models requires connectivity. |

The speech presets use `distil-large-v3` for English and `large-v3-turbo` for Hindi. Mixed mode uses `large-v3-turbo` plus the `base` language detector. Transcription runs locally on the CPU using CTranslate2 with INT8 computation.

## Projects and personal data

| Item | Installed application | Running from source |
| --- | --- | --- |
| Data directory | `%LOCALAPPDATA%\Red Enclosure` | `code\` |
| Saved projects | `saved_projects\<project>\circuit.json` | Same relative path |
| Component library | `components.db` | Same relative path |
| Preferences | `settings.json` | Same relative path |
| Downloaded speech models | `models\` | Same relative path |

To move your work, close the app and copy **both** `saved_projects` and `components.db` from the data directory. Project files can refer to components by name. A project JSON file alone may leave out the images needed to reconstruct the layout.

## Run from source

The reference development environment is **Windows x64, standard CPython 3.13, Tkinter and a 64-bit MinGW-w64 C++17 compiler**. The commands below use Windows Command Prompt. A source checkout may omit compiled libraries, the populated component database, downloaded tools and model files.

### 1. Set up Python

```cmd
git clone https://github.com/Muzamil4266/Red-Enclosure-Design-and-Mechanical.git
cd Red-Enclosure-Design-and-Mechanical
py -3.13 -m venv .venv
call .venv\Scripts\activate.bat
cd code
python -m pip install Pillow numpy opencv-python customtkinter onnxruntime faster-whisper ctranslate2 av PyMuPDF pygame moderngl glcontext Send2Trash tqdm huggingface-hub
```

Use the same Python interpreter to build and run the native extensions. For example, a file ending in `.cp313-win_amd64.pyd` targets 64-bit CPython 3.13 on Windows.

### 2. Prepare the native engines

Python handles the interface and calls compiled C++ extensions. The small Python modules that expose those functions are still required. The migrated operations have no Python fallback.

| Native extension | Responsibilities |
| --- | --- |
| `_red_workers` | Canvas geometry, rendering, selection, erasing and image duplicate detection |
| `_red_workspace` | Undo and redo, zoom, text editing, project storage and serialization |
| `_red_editor` | Picture transforms, tables, mouse events, drawing tools and PDF duplicate detection |
| `_red_extras` | OCR image processing, component storage and Android touch analysis |

For the four-extension version, confirm that all four source directories exist under `native_cpp`. If your checkout lacks a directory, obtain the matching source revision before building. Keep the bundled pybind11 headers under `native_cpp\workers\include`.

With `g++` on `PATH`, run from `code`:

```cmd
where g++
python native_cpp\workers\build.py
python native_cpp\workspace\build.py
python native_cpp\editor\build.py
python native_cpp\extras\build.py
```

The core and duplicate engines are separate DLLs. To build them with CMake and MinGW Makefiles, run:

```cmd
cmake -S native_cpp\red_core -B build\red_core -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build\red_core
cmake --install build\red_core --prefix .
cmake -S native_cpp\duplicate_engine -B build\duplicate_engine -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build\duplicate_engine
cmake --install build\duplicate_engine --prefix .
```

### 3. Check the runtime assets

All paths in this table are relative to `code\`. Installing Python packages alone does not supply these project-specific files.

| Location | Required contents |
| --- | --- |
| `native_bins\` | `red_core.dll`, `duplicate_engine.dll`, `ocr_engine.dll` and the matching `onnxruntime.dll` |
| `ocr_models\` | `det.onnx`, `rec.onnx` and `keys.txt` |
| `platform-tools\` | `adb.exe`, `AdbWinApi.dll` and `AdbWinUsbApi.dll` |
| `scrcpy_tools\<version>\` | A complete scrcpy Windows distribution with `scrcpy.exe`, `scrcpy-server` and its runtime DLLs |
| `code\` root | A populated `components.db`, `app_icon.ico`, `realistic_eye.py` and the compiled `flatten.exe` utility |

For OCR setup, inspect `get_ocr_models.bat` and the compiler-specific `native_cpp\build_ocr_engine*.bat` scripts. The native OCR DLL and the Python ONNX Runtime package serve separate callers. Keep both when preparing the full application.

### 4. Test and launch

```cmd
python main.py --self-test
python main.py
```

The self-test opens a test window, checks application imports and bundled files, reads the component database, locates the phone tools and runs OCR on a sample page. It writes `self_test_report.txt` in the data directory. A successful result does not verify a physical phone connection or transcription with downloaded model weights.

For targeted checks in the four-extension version, run:

```cmd
python verify_red_workers.py
python verify_red_workspace.py
python verify_red_editor.py
python verify_red_extras.py
```

## Build a Windows installer

The lean packaging workflow uses **PyInstaller 6** and **Inno Setup 6**. It requires a working source installation and the separate `Red_Lean_Build_v3.zip` build recipe. The ZIP contains its own spec and installer configuration. An older repository build script may produce a different bundle.

Before distributing a build, review the contents of `components.db`. The installer includes a compacted copy of that library, including imported images and metadata.

Place the build ZIP in `code\` and run:

```cmd
python -m pip install "pyinstaller>=6,<7"
python Red_Lean_Build_v3.zip
```

For a portable folder without Inno Setup, use `python Red_Lean_Build_v3.zip --folder-only`.

The builder creates a new `dist\lean-<timestamp>\` directory. Installer mode produces `Red_Enclosure_Setup.exe`. Review `size.txt` for the compressed and installed payload sizes, `files.csv` for individual files, and the build logs for diagnostics. Test the release on a clean Windows machine before publishing.

## Troubleshooting

| Symptom | First check |
| --- | --- |
| `ModuleNotFoundError` for a `_red_*` module | Verify the active Python version and rebuild the matching extension from `code\`. |
| `DLL load failed` | Check the x64 architecture and the required files in `native_bins\`. |
| Empty component sidebar | Check the active data directory for a populated `components.db`. An empty database can exist even when the original library is missing. |
| OCR fails to initialize | Verify both OCR DLLs, both ONNX models and their matching character dictionary. |
| Phone is missing | Run `platform-tools\adb.exe devices` and check the authorization prompt on the device. |
| Transcription requests a download | Check that the selected language preset and its required models are available locally. |

## License

See [LICENSE](LICENSE) for the project terms. Third-party libraries, models and external tools retain their respective licenses.
