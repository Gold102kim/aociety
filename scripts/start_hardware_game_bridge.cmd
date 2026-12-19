@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not defined AOCIETY_RESIDENT_PORT set "AOCIETY_RESIDENT_PORT=8000"
if not defined AOCIETY_PYTHON_PATH if exist "runtime\aociety-python\Scripts\python.exe" set "AOCIETY_PYTHON_PATH=runtime\aociety-python\Scripts\python.exe"
if not defined AOCIETY_PYTHON_PATH set "AOCIETY_PYTHON_PATH=python"
"%AOCIETY_PYTHON_PATH%" -m uvicorn services.app:app --host 127.0.0.1 --port "%AOCIETY_RESIDENT_PORT%" --log-level info
