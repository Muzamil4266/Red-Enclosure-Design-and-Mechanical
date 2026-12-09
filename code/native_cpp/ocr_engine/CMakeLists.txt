cmake_minimum_required(VERSION 3.20)
project(ocr_engine CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")   # static CRT: no vcruntime dependency, matches the OpenCV static build
  add_compile_options(/utf-8 /EHsc /O2)
elseif(MINGW)
  add_compile_options(-O2)
endif()

# ONNX Runtime: pass -DORT_ROOT=<unzipped onnxruntime package>, or -DORT_INC=... -DORT_LIB=...
set(ORT_ROOT "" CACHE PATH "ONNX Runtime package folder")
find_path(ORT_INC NAMES onnxruntime_cxx_api.h
          HINTS ${ORT_ROOT}/include ${ORT_ROOT}/include/onnxruntime)
if(MINGW)
  # MinGW links straight against onnxruntime.dll (only its C API is used, so MSVC-built ORT is fine)
  find_file(ORT_LIB NAMES onnxruntime.dll HINTS ${ORT_ROOT}/lib)
else()
  find_library(ORT_LIB NAMES onnxruntime HINTS ${ORT_ROOT}/lib)
endif()
if(NOT ORT_INC OR NOT ORT_LIB)
  message(FATAL_ERROR "ONNX Runtime not found. Use -DORT_ROOT=<folder with include and lib>")
endif()

# OpenCV: only core + imgproc (static build, see build_ocr_engine*.bat)
set(OpenCV_STATIC ON)
find_package(OpenCV REQUIRED COMPONENTS core imgproc)

add_library(ocr_engine SHARED ocr_engine.cpp)
set_target_properties(ocr_engine PROPERTIES PREFIX "" OUTPUT_NAME "ocr_engine")
target_include_directories(ocr_engine PRIVATE ${ORT_INC} ${OpenCV_INCLUDE_DIRS})
target_link_libraries(ocr_engine PRIVATE ${ORT_LIB} ${OpenCV_LIBS})
if(MINGW)
  # no libstdc++-6.dll / libgcc / libwinpthread next to the dll
  target_link_options(ocr_engine PRIVATE -static -static-libgcc -static-libstdc++)
endif()
