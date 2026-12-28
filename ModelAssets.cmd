@echo off
setlocal
cd /d "%~dp0"
set "PYTHONUTF8=1"
if not exist ".venv\Scripts\python.exe" (
    python -m venv .venv || goto failed
)
".venv\Scripts\python.exe" -m pip install "numpy>=1.24,<3" || goto failed
".venv\Scripts\python.exe" tools\model_assets.py || goto failed
pause
exit /b 0
:failed
echo Check Python, network and format 6 input files.
pause
exit /b 1
