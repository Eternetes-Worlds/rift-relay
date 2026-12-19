@echo off
setlocal
cd /d "%~dp0"
if not defined UE59_ROOT set "UE59_ROOT=%USERPROFILE%\Epic Games\UE_5.9"
if not exist "%UE59_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" set "UE59_ROOT=%ProgramFiles%\Epic Games\UE_5.9"
set "EDITOR=%UE59_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe"
set "PROJECT=%~dp0RiftRelay.uproject"
if not exist "%EDITOR%" (
    echo Set UE59_ROOT to the location of UE_5.9.
    pause
    exit /b 1
)
if not exist "%~dp0Binaries\Win64\UnrealEditor-RiftRelay.dll" goto build
if /I "%~1"=="build" goto build
if /I "%~1"=="steam" goto build
goto run
:build
call "%UE59_ROOT%\Engine\Build\BatchFiles\Build.bat" RiftRelayEditor Win64 Development "-Project=%PROJECT%" -WaitMutex -NoHotReload -NoHotReloadFromIDE
if errorlevel 1 (
    echo Build failed. See the UnrealBuildTool log.
    pause
    exit /b 1
)
if /I "%~1"=="build" exit /b 0
:run
set "MAP=/Engine/Maps/Entry"
set "NETWORK=-NoSteam"
if /I "%~1"=="steam" set "NETWORK=-CustomConfig=SteamTest -RRSteam"
set "DISPLAY_MODE=-fullscreen"
if /I "%~1"=="host" set "DISPLAY_MODE=-windowed -ResX=1280 -ResY=720"
if /I "%~1"=="join" set "DISPLAY_MODE=-windowed -ResX=1280 -ResY=720"
if /I "%~1"=="host" set "MAP=/Engine/Maps/Entry?listen"
if /I "%~1"=="test" goto test
if /I "%~1"=="join" goto join
:start
start "Rift Relay" "%EDITOR%" "%PROJECT%" %MAP% -game -NoLiveCoding -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False -NoSplash %DISPLAY_MODE% %NETWORK% -dx11
exit /b 0
:join
set "MAP="
set "RELAY_JOIN_IP="
set /p "RELAY_JOIN_IP=Host IPv4 (Enter = 127.0.0.1): "
for /f "delims=" %%i in ('powershell.exe -NoProfile -Command "$s=$env:RELAY_JOIN_IP; if (!$s) { $s='127.0.0.1' }; $addr=$null; if ([Net.IPAddress]::TryParse($s,[ref]$addr) -and $addr.AddressFamily -eq 'InterNetwork') { $addr.ToString() }"') do set "MAP=%%i"
if defined MAP goto start
echo Invalid IPv4 address.
pause
exit /b 1
:test
"%UE59_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJECT%" -game -nullrhi -NoSound -unattended -NoLiveCoding -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False -RRTest -RRBots=3 -stdout -FullStdOutLogOutput
exit /b %errorlevel%
