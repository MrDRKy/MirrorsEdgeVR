$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$source = [IO.File]::ReadAllText((Join-Path $root 'launcher-app\Launcher.cs'))
foreach ($flag in '--test-desktop','--test-config','--test-result','--test-play') { if (-not $source.Contains($flag)) { throw "Safety: launcher does not support isolated flag $flag" } }
$tmp = Join-Path $env:TEMP ('mevr-real-ui-' + [guid]::NewGuid().ToString('N'))
$old = @{ LOCALAPPDATA=$env:LOCALAPPDATA; USERPROFILE=$env:USERPROFILE }
try {
    $pkg=Join-Path $tmp 'package'; $game=Join-Path $tmp 'game'; $desktop=Join-Path $tmp 'desktop'; $cfg=Join-Path $tmp 'config'; $result=Join-Path $tmp 'result.txt'
    New-Item -ItemType Directory -Force "$pkg\build\game", "$pkg\build\host", "$pkg\tools", "$game\Binaries", $desktop, $cfg | Out-Null
    foreach ($f in 'installed_vr.ps1','install.ps1','Launch-MirrorEdgeVR.cmd') { Copy-Item -LiteralPath (Join-Path $root $f) -Destination $pkg }
    foreach ($f in 'pair_check.ps1','Find-MirrorsEdge.ps1','VrTutorialText.ps1') { Copy-Item -LiteralPath (Join-Path $root "tools\$f") -Destination "$pkg\tools" }
    foreach ($f in @("$pkg\build\game\d3d9.dll", "$pkg\build\host\mevr_host.exe", "$game\Binaries\MirrorsEdge.exe")) { [IO.File]::WriteAllText($f,'fake') }
    & (Join-Path $root 'launcher-app\build_launcher.ps1') -OutputDirectory $pkg
    $env:LOCALAPPDATA=Join-Path $tmp 'local'; $env:USERPROFILE=Join-Path $tmp 'profile'
    $args=@('--no-network','--test-install',"`"$game`"",'--test-desktop',"`"$desktop`"",'--test-config',"`"$cfg`"",'--test-result',"`"$result`"")
    $p=Start-Process -FilePath "$pkg\MirrorsEdgeVR.exe" -ArgumentList $args -PassThru
    if (-not $p.WaitForExit(30000)) { Stop-Process -Id $p.Id -Force; throw 'Launcher test timed out' }
    if (-not (Test-Path $result) -or (Get-Content $result -Raw).Trim() -ne 'ok') { throw 'Launcher did not report successful installation' }
    if ((Get-FileHash "$game\Binaries\d3d9.dll").Hash -ne (Get-FileHash "$pkg\build\game\d3d9.dll").Hash) { throw 'Installed DLL does not match package' }
    if (-not (Test-Path "$pkg\build\installed-vr\state.json")) { throw 'Install state missing' }
    $sc=(New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $desktop "Mirror's Edge VR.lnk"))
    if ($sc.TargetPath -ne "$pkg\MirrorsEdgeVR.exe") { throw 'Shortcut does not point to launcher' }
    $witness=Join-Path $tmp 'play.txt'
    $headset=@'
param([switch]$Puppet, [switch]$WideFov, [string]$HostExe, [string]$Game)
[IO.File]::WriteAllText($env:MEVR_TEST_PLAY_WITNESS, $Game)
exit 0
'@
    [IO.File]::WriteAllText("$pkg\tools\headset_test.ps1",$headset,[Text.UTF8Encoding]::new($true))
    $env:MEVR_TEST_PLAY_WITNESS=$witness
    $playResult=Join-Path $tmp 'play-result.txt'
    $p=Start-Process -FilePath "$pkg\MirrorsEdgeVR.exe" -ArgumentList @('--no-network','--test-play','--test-result',"`"$playResult`"") -PassThru
    if (-not $p.WaitForExit(30000)) { Stop-Process -Id $p.Id -Force; throw 'Play test timed out' }
    if (-not (Test-Path $playResult) -or (Get-Content $playResult -Raw).Trim() -ne 'ok' -or -not (Test-Path $witness) -or (Get-Content $witness -Raw) -ne $game) { throw 'Launcher failed to reach the fake host through the installed pair' }
    Write-Host 'PASS launcher to real installer on isolated fake game'
} finally {
    $env:LOCALAPPDATA=$old.LOCALAPPDATA; $env:USERPROFILE=$old.USERPROFILE; $env:MEVR_TEST_PLAY_WITNESS=$null
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
}
