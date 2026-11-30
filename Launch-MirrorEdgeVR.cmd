@echo off
setlocal
rem Argument "record": quiet mode for video recording (no diagnostic logs, no spectator).
if /i "%~1"=="record" set "MEVR_RECORD=1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0installed_vr.ps1"
set "result=%errorlevel%"
if not "%result%"=="0" pause
exit /b %result%
