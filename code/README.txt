Red Enclosure | Windows x64 distribution build

Place the ZIP in the application code directory. Close the program first.
Run these commands in that directory using Windows Command Prompt.

    python Red_Lean_Build_v3.zip

For a portable application folder without Setup, use this command instead.

    python Red_Lean_Build_v3.zip --folder-only

The build uses your existing 64-bit CPython 3.13 environment, PyInstaller 6,
Inno Setup 6 (installer mode only), application packages and existing compiled
extensions. It never runs pip or downloads tools. Use the same Python that
passes python main.py --self-test. Rebuild any stale native binaries first.
The source database must contain the library you intend to distribute.
All its component rows, image data and metadata go into the release. Check
you want to share those contents before distributing the resulting installer.

The ZIP contains the complete replacement spec, the Inno recipe and the
build driver. The driver stages files in a temporary folder and generates
runtime.json for the spec. Run the ZIP directly. Running the old batch file
would invoke the old spec. No old build folders are deleted.

Find the latest dist/lean-YYYYMMDD-HHMMSS folder for Setup, or for a complete
portable folder if requested. Distribute only the installer EXE or the complete
portable folder. Keep the reports and logs private. The main EXE in a portable
folder needs its adjacent _internal directory.

size.txt shows the real uncompressed file total, the largest groups, any big
identical files and the compressed installer size. files.csv lists every file
in the payload. Windows Installed Apps may report a different figure. Compare
fresh installations. An in-place upgrade may retain obsolete files. A writable
component database is seeded separately on first launch. Downloaded speech
models and saved projects use additional space.

The current application still needs external ClamAV and aria2 programs for
their respective tools. Whisper weights are downloaded on demand as before.
The build retains OCR resources and the Whisper speech detection model.
Use the new installed build on a clean Windows machine to check mirroring,
live phone input, rendering and a real audio transcription before release.
