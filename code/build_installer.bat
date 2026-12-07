@echo off
setlocal
cd /d "%~dp0"

set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
    echo ERROR: ISCC.exe not found. Install Inno Setup 6.
    exit /b 1
)

echo [1/4] Clean build and dist...
if exist build rmdir /s /q build
if exist dist rmdir /s /q dist

echo [2/4] Make icon from PNG...
python make_icon.py || goto :fail

echo [3/4] PyInstaller...
python -m PyInstaller "Red Enclosure.spec" --noconfirm --clean || goto :fail

echo [4/4] Inno Setup...
"%ISCC%" "Red_Enclosure_Setup.iss" || goto :fail

echo.
echo DONE: dist\Red_Enclosure_Setup.exe
exit /b 0

:fail
echo.
echo BUILD FAILED.
exit /b 1
