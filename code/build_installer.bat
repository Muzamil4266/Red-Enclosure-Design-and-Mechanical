@echo off
setlocal
cd /d "%~dp0"

set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
    echo ERROR: ISCC.exe not found. Install Inno Setup 6.
    exit /b 1
)

echo [1/5] Clean build and dist...
if exist build rmdir /s /q build
if exist dist rmdir /s /q dist

echo [2/5] Make icon from PNG...
if exist "app_icon.ico" (
    echo app_icon.ico already exists - skipping make_icon.py
) else (
    python make_icon.py || goto :fail
)

echo Building flatten.exe...
g++ -std=c++17 -O2 -municode -mwindows -static flatten.cpp -o flatten.exe -lcomctl32 -lole32 -lshell32 -lshlwapi -luuid || goto :fail

echo [3/5] PyInstaller...
python -m PyInstaller "Red Enclosure.spec" --noconfirm --clean || goto :fail

echo [4/5] Check bundle: needed files in, unneeded stuff out...
python check_bundle.py || goto :fail

echo [5/5] Inno Setup...
"%ISCC%" "Red_Enclosure_Setup.iss" || goto :fail

echo.
echo DONE: dist\Red_Enclosure_Setup.exe
exit /b 0

:fail
echo.
echo BUILD FAILED.
exit /b 1
