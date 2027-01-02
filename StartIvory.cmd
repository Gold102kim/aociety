@echo off
cd /d "%~dp0"
if not exist config\game.local.json copy /Y config\game.twilight.example.json config\game.local.json >nul
if not exist dist-electron\main.js call pnpm build:compile
if errorlevel 1 exit /b 1
if not exist node_modules\electron\dist\electron.exe node node_modules\electron\install.js
if errorlevel 1 exit /b 1
start "" "node_modules\electron\dist\electron.exe" .
