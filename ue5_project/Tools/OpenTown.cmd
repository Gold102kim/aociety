@echo off
setlocal
set "MODE="
if /i "%~1"=="/studio" set "MODE=-CharacterStudio"
if /i "%~2"=="/studio" set "MODE=-CharacterStudio"
for %%P in ("%~dp0..\Aociety.uproject") do set "PROJECT=%%~fP"
set "EDITOR=Engine\Binaries\Win64\UnrealEditor.exe"
set "UE=%UE_5_8_ROOT%"
if not exist "%UE%\%EDITOR%" (
    for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.8" /v InstalledDirectory 2^>nul') do set "UE=%%B"
)
if not exist "%UE%\%EDITOR%" set "UE=%ProgramFiles%\Epic Games\UE_5.8"
if not exist "%UE%\%EDITOR%" set "UE=D:\UE_5.8"
if not exist "%UE%\%EDITOR%" (
    echo Unreal Engine 5.8 was not found. Set UE_5_8_ROOT to the directory containing Engine.
    pause
    exit /b 1
)
if not defined UE-LocalDataCachePath if exist "D:\UECache\Aociety\" set "UE-LocalDataCachePath=D:\UECache\Aociety"
rem The imported character is self-contained. The Tripo bridge is optional.
if not exist "%~dp0..\Binaries\Win64\UnrealEditor-Aociety.dll" goto build
if /i "%~1"=="/build" goto build
if /i "%~2"=="/build" goto build
goto launch

:build
call "%UE%\Engine\Build\BatchFiles\Build.bat" AocietyEditor Win64 Development "-Project=%PROJECT%" -WaitMutex -DisablePlugin=Tripo3DUEBridge -MaxParallelActions=1
if errorlevel 1 (
    echo Could not build AocietyEditor. See the build messages above.
    pause
    exit /b 1
)

:launch
rem Avoid Windows bitmap scaling on high-DPI monitors. The override is local to this run.
start "" "%UE%\%EDITOR%" "%PROJECT%" -game %MODE% -DisablePlugins=Tripo3DUEBridge -windowed -ResX=1920 -ResY=1080 -NoSplash -NoScreenMessages "-ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True"
