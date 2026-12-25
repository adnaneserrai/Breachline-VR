@echo off
rem Turns off Asynchronous Spacewarp, which can hold Quest Link at half its
rem refresh rate (36 fps at 72 Hz), then starts the mod.
rem Link turns it back on when it restarts, so use this file every time.
cd /d "%~dp0"
set "TOOL=%OculusBase%"
if not defined TOOL set "TOOL=%ProgramFiles%\Oculus\"
set "TOOL=%TOOL%Support\oculus-diagnostics\OculusDebugToolCLI.exe"
if exist "%TOOL%" (
  "%TOOL%" -f "%~dp0quest-link-asw-off.txt"
) else (
  echo Meta Horizon Link was not found, starting without changing Spacewarp.
)
start "" "%~dp0breachline.exe" -singleplayer
