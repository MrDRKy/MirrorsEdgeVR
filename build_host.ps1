# Сборка XR-хоста (x64) и стенда (x86). Запуск: powershell -ExecutionPolicy Bypass -File build_host.ps1
# CRT: MD (VC++ 2015-2022 x64 runtime). /MT was tried 28.11: LNK2038 RuntimeLibrary mismatch, third_party openxr_loader.lib is /MD.
# The player installer checks the runtime instead (installed_vr.ps1).
param([string]$OutDir)
$ErrorActionPreference = 'Stop'
$r = $PSScriptRoot
if(-not $OutDir){$OutDir=Join-Path $r 'build/host'}
$vg = Join-Path $r 'third_party\ViGEmClient'
$inc = Join-Path $r 'third_party\openxr\include'
& "$r\build_cl.ps1" -Arch x64 -Out (Join-Path $OutDir 'mevr_host.exe') -Src @("$r\host\mevr_host.cpp","$r\host\vpad.cpp","$vg\src\ViGEmClient.cpp") -Include @((Resolve-Path $inc).Path,"$vg\include") -Crt MD -Extra "/DMEVR_WITH_VIGEM","/utf-8","/wd4828","setupapi.lib", "$r\third_party\openxr\x64\openxr_loader.lib","user32.lib","d3d11.lib","d3dcompiler.lib","gdi32.lib","user32.lib","dxgi.lib","advapi32.lib","ole32.lib","shell32.lib","shlwapi.lib","cfgmgr32.lib","bcrypt.lib","winmm.lib"
& "$r\build_cl.ps1" -Arch x86 -Out (Join-Path $OutDir 'fake_game.exe') -Src "$r\host\fake_game.cpp"
