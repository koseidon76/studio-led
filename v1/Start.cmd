@echo off
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" (
  python -m venv .venv || goto fail
)
if not exist ".venv\studio-ready" (
  .venv\Scripts\python.exe -m pip install -r requirements.txt || goto fail
  echo installed > .venv\studio-ready
)
.venv\Scripts\python.exe studio.py || goto fail
exit /b
:fail
echo Check Python, Tk, and the installation messages above.
pause
exit /b 1
