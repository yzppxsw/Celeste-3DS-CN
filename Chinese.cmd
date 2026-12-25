@echo off
setlocal
cd /d "%~dp0"
set "PYTHONUTF8=1"
if not exist ".venv\Scripts\python.exe" (
    python -m venv .venv || goto failed
)
".venv\Scripts\python.exe" -m pip install "numpy>=1.24,<3" "Pillow>=10,<13" || goto failed
".venv\Scripts\python.exe" tools\chinese.py || goto failed
pause
exit /b 0
:failed
echo Check your Python 3.10-3.13 installation, network and Celeste folder.
pause
exit /b 1
