@echo off
setlocal
cd /d "%~dp0"
if exist "%LOCALAPPDATA%\StockAnalytics\msys64\usr\bin\g++.exe" set "PATH=%LOCALAPPDATA%\StockAnalytics\msys64\usr\bin;%PATH%"
set "PYTHONUTF8=1"
python -u serve.py
if errorlevel 1 pause
