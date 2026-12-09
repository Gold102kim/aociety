@echo off
setlocal
cd /d E:\Aociety-NEW
set "AOCIETY_HARDWARE_URL=http://haicoin-desktop.local:8090"
set "NO_PROXY=localhost,127.0.0.1,haicoin-desktop.local"
set "no_proxy=%NO_PROXY%"
python -m uvicorn services.app:app --host 0.0.0.0 --port 8004 --log-level info
