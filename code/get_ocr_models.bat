@echo off
setlocal
cd /d "%~dp0"
if not exist ocr_models mkdir ocr_models
echo Downloading PP-OCRv5 mobile detection model...
curl -L -f -o ocr_models\det.onnx https://huggingface.co/PaddlePaddle/PP-OCRv5_mobile_det_onnx/resolve/main/inference.onnx || goto :fail
echo Downloading PP-OCRv5 mobile recognition model...
curl -L -f -o ocr_models\rec.onnx https://huggingface.co/PaddlePaddle/PP-OCRv5_mobile_rec_onnx/resolve/main/inference.onnx || goto :fail
echo Downloading character dictionary...
curl -L -f -o ocr_models\keys.txt https://raw.githubusercontent.com/PaddlePaddle/PaddleOCR/main/ppocr/utils/dict/ppocrv5_dict.txt || goto :fail
dir ocr_models
echo.
echo DONE. det.onnx, rec.onnx and keys.txt are in ocr_models\
exit /b 0
:fail
echo.
echo DOWNLOAD FAILED. Check internet, or download the 3 files by hand into ocr_models\ with these names:
echo   det.onnx  from huggingface.co/PaddlePaddle/PP-OCRv5_mobile_det_onnx  (file inference.onnx)
echo   rec.onnx  from huggingface.co/PaddlePaddle/PP-OCRv5_mobile_rec_onnx  (file inference.onnx)
echo   keys.txt  = ppocrv5_dict.txt from github.com/PaddlePaddle/PaddleOCR/tree/main/ppocr/utils/dict
exit /b 1
