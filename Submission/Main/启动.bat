@echo off
cd /d "%~dp0Backend"
python serve.py
if errorlevel 1 pause
