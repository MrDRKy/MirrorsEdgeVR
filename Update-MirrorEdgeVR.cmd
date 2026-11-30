@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\Update-MirrorEdgeVR.ps1" -Apply
if errorlevel 1 pause
