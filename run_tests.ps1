# Сборка и запуск автотестов ядра (x64 и x86). Вывод: только упавшие проверки и итог.
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'
$out = Join-Path $root 'build\tests'
New-Item -ItemType Directory -Force $out | Out-Null
$srcs = (Get-ChildItem (Join-Path $root 'tests') -Filter *.cpp | % { '"' + $_.FullName + '"' }) -join ' '
$response = Join-Path $out 'test_sources.rsp'
[IO.File]::WriteAllText($response, $srcs, [Text.UTF8Encoding]::new($false))
$exit = 0
foreach ($arch in 'x64', 'x86') {
    $exe = Join-Path $out "tests_$arch.exe"
    $inst = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
    $cmd = "set `"PATH=%PATH%;$inst`" && call `"$vcvars`" $arch >nul && cl /nologo /utf-8 /std:c++17 /EHsc /W3 /O2 /Fo`"$out\\$arch\\`" /Fe`"$exe`" @`"$response`" 2>&1"
    New-Item -ItemType Directory -Force (Join-Path $out $arch) | Out-Null
    $build = cmd /c $cmd
    if ($LASTEXITCODE -ne 0) { Write-Host "[$arch] BUILD FAILED"; $build | Where-Object { $_ -match "error|fatal" } | Select-Object -First 30; $exit = 2; continue }
    Write-Host "[$arch]"
    & $exe
    if ($LASTEXITCODE -ne 0) { $exit = 1 }
}
exit $exit
