@echo off
setlocal
pushd "%~dp0" || exit /b 1

set "msys_bin=%LOCALAPPDATA%\StockAnalytics\msys64\usr\bin"
set "backend=gui\build\backend-windows\stock_gui.exe"
if not exist "%msys_bin%\msys-2.0.dll" goto missing_build
if not exist "%backend%" goto missing_build
if not exist "gui\frontend\dist\index.html" goto missing_build

set "PATH=%msys_bin%;%PATH%"
set "LC_ALL=C.UTF-8"
set "MSYS=winsymlinks:sys"
if not defined GUI_BACKEND_PORT set "GUI_BACKEND_PORT=8080"

"%backend%" --port "%GUI_BACKEND_PORT%" --data-dir demo-data --work-dir gui/runtime/demo-work %*
set "status=%ERRORLEVEL%"
popd
exit /b %status%

:missing_build
echo The Stock Analytics Windows build or its MSYS2 runtime could not be found.
popd
exit /b 1
