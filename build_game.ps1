# Сборка прокси d3d9.dll (x86) -> build\game\d3d9.dll
$ErrorActionPreference = 'Stop'
$r = $PSScriptRoot
& "$r\build_cl.ps1" -Arch x86 -Out "$r\build\game\d3d9.dll" -Src "$r\game\d3d9_proxy.cpp" -Extra "/LD","/link","/DEF:$r\game\d3d9.def","user32.lib","d3d9.lib","winmm.lib"
