@echo off
setlocal
cd /d "%~dp0"
set "NATIVE=%~dp0"
set "DEPS=%NATIVE%deps"
set "OUT=%NATIVE%..\native_bins"
set "ORTVER=1.20.1"
set "OCVVER=4.10.0"
if not exist "%DEPS%" mkdir "%DEPS%"
if not exist "%OUT%" mkdir "%OUT%"

echo [1/6] Visual Studio C++ tools + CMake...
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSW%" goto :novs
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT goto :novs
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :fail
where cmake >nul 2>nul || goto :nocmake
where curl >nul 2>nul || goto :nocurl

echo [2/6] ONNX Runtime %ORTVER%...
set "ORT=%DEPS%\onnxruntime-win-x64-%ORTVER%"
if exist "%ORT%\include\onnxruntime_cxx_api.h" goto :ort_ok
curl -L -f -o "%DEPS%\ort.zip" https://github.com/microsoft/onnxruntime/releases/download/v%ORTVER%/onnxruntime-win-x64-%ORTVER%.zip || goto :ort_fail
tar -xf "%DEPS%\ort.zip" -C "%DEPS%" || goto :fail
:ort_ok

echo [3/6] OpenCV %OCVVER% static, core + imgproc only (first time ~10-20 min)...
set "OCV=%DEPS%\opencv_install"
if exist "%OCV%\OpenCVConfig.cmake" goto :ocv_ok
if exist "%DEPS%\opencv-%OCVVER%\CMakeLists.txt" goto :ocv_src
curl -L -f -o "%DEPS%\opencv.zip" https://github.com/opencv/opencv/archive/refs/tags/%OCVVER%.zip || goto :fail
tar -xf "%DEPS%\opencv.zip" -C "%DEPS%" || goto :fail
:ocv_src
cmake -S "%DEPS%\opencv-%OCVVER%" -B "%DEPS%\opencv_build" -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=%OCV%" "-DBUILD_LIST=core,imgproc" -DBUILD_SHARED_LIBS=OFF -DBUILD_opencv_world=OFF -DBUILD_TESTS=OFF -DBUILD_PERF_TESTS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_DOCS=OFF -DBUILD_opencv_apps=OFF -DBUILD_JAVA=OFF -DBUILD_opencv_python3=OFF -DBUILD_WITH_STATIC_CRT=ON -DWITH_IPP=OFF -DWITH_ITT=OFF -DWITH_OPENCL=OFF -DWITH_CUDA=OFF -DWITH_OPENEXR=OFF -DWITH_TBB=OFF -DWITH_OPENMP=OFF -DWITH_ADE=OFF || goto :fail
cmake --build "%DEPS%\opencv_build" || goto :fail
cmake --install "%DEPS%\opencv_build" || goto :fail
:ocv_ok

echo [4/6] stb_image.h...
if exist "%NATIVE%ocr_engine\stb_image.h" goto :stb_ok
curl -L -f -o "%NATIVE%ocr_engine\stb_image.h" https://raw.githubusercontent.com/nothings/stb/master/stb_image.h || goto :fail
:stb_ok

echo [5/6] Build ocr_engine.dll...
cmake -S "%NATIVE%ocr_engine" -B "%DEPS%\ocr_build" -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release "-DORT_ROOT=%ORT%" "-DOpenCV_DIR=%OCV%" || goto :fail
cmake --build "%DEPS%\ocr_build" || goto :fail

echo [6/6] Copy to native_bins...
copy /y "%DEPS%\ocr_build\ocr_engine.dll" "%OUT%\" >nul || goto :fail
copy /y "%ORT%\lib\onnxruntime.dll" "%OUT%\" >nul || goto :fail
dir "%OUT%"
echo.
echo DONE: native_bins\ocr_engine.dll + onnxruntime.dll
exit /b 0

:novs
echo ERROR: Visual Studio C++ build tools not found.
echo Install "Build Tools for Visual Studio" with the "Desktop development with C++" workload, then run again.
exit /b 1
:nocmake
echo ERROR: cmake not found. Run:  winget install Kitware.CMake   then open a NEW cmd window.
exit /b 1
:nocurl
echo ERROR: curl not found (needs Windows 10 or newer).
exit /b 1
:ort_fail
echo ERROR: ONNX Runtime download failed. Download onnxruntime-win-x64-%ORTVER%.zip by hand from
echo   https://github.com/microsoft/onnxruntime/releases/tag/v%ORTVER%
echo and unzip it into %DEPS%  so that this file exists:  %ORT%\include\onnxruntime_cxx_api.h
exit /b 1
:fail
echo.
echo BUILD FAILED.
exit /b 1
