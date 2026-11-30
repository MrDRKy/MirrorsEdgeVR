$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$tmp = Join-Path $env:TEMP ('mevr-shortcut-' + [guid]::NewGuid().ToString('N'))
$old = @{ LOCALAPPDATA=$env:LOCALAPPDATA; USERPROFILE=$env:USERPROFILE }
try {
    $pkg=Join-Path $tmp 'package'; $game=Join-Path $tmp 'game'; $desktop=Join-Path $tmp 'desktop'; $cfg=Join-Path $tmp 'config'
    New-Item -ItemType Directory -Force "$pkg\build\game", "$pkg\build\host", "$pkg\tools", "$game\Binaries", $desktop, $cfg | Out-Null
    foreach ($f in 'installed_vr.ps1','install.ps1','Launch-MirrorEdgeVR.cmd') { Copy-Item -LiteralPath (Join-Path $root $f) -Destination $pkg }
    foreach ($f in 'pair_check.ps1','Find-MirrorsEdge.ps1','VrTutorialText.ps1') { Copy-Item -LiteralPath (Join-Path $root "tools\$f") -Destination "$pkg\tools" }
    foreach ($f in @("$pkg\build\game\d3d9.dll", "$pkg\build\host\mevr_host.exe", "$pkg\MirrorsEdgeVR.exe", "$game\Binaries\MirrorsEdge.exe")) { [IO.File]::WriteAllText($f,'fake') }
    $env:LOCALAPPDATA=Join-Path $tmp 'local'; $env:USERPROFILE=Join-Path $tmp 'profile'
    $shortcut=Join-Path $desktop "Mirror's Edge VR.lnk"
    $sc=(New-Object -ComObject WScript.Shell).CreateShortcut($shortcut); $sc.TargetPath=Join-Path $pkg 'Launch-MirrorEdgeVR.cmd'; $sc.Save()
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Install -Game $game -DesktopDirectory $desktop -ConfigDir $cfg 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Install failed: $out" }
    $sc=(New-Object -ComObject WScript.Shell).CreateShortcut($shortcut)
    if ($sc.TargetPath -ne (Join-Path $pkg 'MirrorsEdgeVR.exe')) { throw "Shortcut does not point to launcher: $($sc.TargetPath)" }
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Uninstall -Game $game -DesktopDirectory $desktop -ConfigDir $cfg 2>&1
    if ($LASTEXITCODE -ne 0 -or (Test-Path $shortcut)) { throw "Uninstall failed: $out" }
    $oldPkg=Join-Path $tmp 'old-package'
    New-Item -ItemType Directory -Force "$oldPkg\tools", "$oldPkg\build\game", "$oldPkg\build\host" | Out-Null
    foreach ($f in 'installed_vr.ps1','install.ps1','Launch-MirrorEdgeVR.cmd') { Copy-Item -LiteralPath (Join-Path $root $f) -Destination $oldPkg }
    foreach ($f in 'pair_check.ps1','Find-MirrorsEdge.ps1','VrTutorialText.ps1') { Copy-Item -LiteralPath (Join-Path $root "tools\$f") -Destination "$oldPkg\tools" }
    [IO.File]::WriteAllText("$oldPkg\build\game\d3d9.dll",'old fake dll'); [IO.File]::WriteAllText("$oldPkg\build\host\mevr_host.exe",'old fake host')
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$oldPkg\installed_vr.ps1" -Install -Game $game -DesktopDirectory $desktop -ConfigDir $cfg 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Old package install failed: $out" }
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Install -Game $game -DesktopDirectory $desktop -ConfigDir $cfg 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Install with existing shortcut failed: $out" }
    $numbered=Join-Path $desktop "Mirror's Edge VR (1).lnk"
    $sc=(New-Object -ComObject WScript.Shell).CreateShortcut($numbered)
    if ($sc.TargetPath -ne (Join-Path $pkg 'MirrorsEdgeVR.exe')) { throw 'Numbered shortcut missing or wrong' }
    $oldSc=(New-Object -ComObject WScript.Shell).CreateShortcut($shortcut)
    if ($oldSc.TargetPath -ne (Join-Path $oldPkg 'Launch-MirrorEdgeVR.cmd')) { throw 'Existing shortcut was modified' }
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Install -Game $game -DesktopDirectory $desktop -ConfigDir $cfg 2>&1
    if ($LASTEXITCODE -ne 0 -or (Test-Path (Join-Path $desktop "Mirror's Edge VR (2).lnk"))) { throw 'Reinstall created a duplicate shortcut' }
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Uninstall -Game $game -DesktopDirectory $desktop -ConfigDir $cfg 2>&1
    if ($LASTEXITCODE -ne 0 -or (Test-Path $numbered) -or -not (Test-Path $shortcut)) { throw 'Uninstall did not preserve the unrelated shortcut' }
    Write-Host 'PASS numbered shortcut, reuse and safe uninstall on fake game'
} finally {
    $env:LOCALAPPDATA=$old.LOCALAPPDATA; $env:USERPROFILE=$old.USERPROFILE
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
}
