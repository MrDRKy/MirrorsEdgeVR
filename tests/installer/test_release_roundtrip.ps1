param([string]$Zip='')
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$tmp=Join-Path $env:TEMP ('mevr-zip-test-' + [guid]::NewGuid().ToString('N'))
$old=@{ LOCALAPPDATA=$env:LOCALAPPDATA; USERPROFILE=$env:USERPROFILE; MEVR_TEST_PLAY_WITNESS=$env:MEVR_TEST_PLAY_WITNESS }
try {
    $pkg=Join-Path $tmp 'package'; $game=Join-Path $tmp 'game'; $desktop=Join-Path $tmp 'desktop'; $cfg=Join-Path $tmp 'config'
    New-Item -ItemType Directory -Force $pkg,"$game\Binaries",$desktop,$cfg | Out-Null
    if (-not $Zip) {
        $output=Join-Path $tmp 'release'
        & (Join-Path $root 'tools\Build-Release.ps1') -OutputDirectory $output
        $version=([IO.File]::ReadAllText((Join-Path $root 'VERSION'))).Trim()
        $Zip=Join-Path $output "MirrorsEdgeVR-v$version.zip"
    }
    Expand-Archive -LiteralPath $Zip -DestinationPath $pkg
    [IO.File]::WriteAllText("$game\Binaries\MirrorsEdge.exe",'fake game')
    $env:LOCALAPPDATA=Join-Path $tmp 'local'; $env:USERPROFILE=Join-Path $tmp 'profile'
    $result=Join-Path $tmp 'install-result.txt'
    $a=@('--no-network','--test-install',"`"$game`"",'--test-desktop',"`"$desktop`"",'--test-config',"`"$cfg`"",'--test-result',"`"$result`"")
    $p=Start-Process -FilePath "$pkg\MirrorsEdgeVR.exe" -ArgumentList $a -PassThru
    if (-not $p.WaitForExit(30000)) { Stop-Process -Id $p.Id -Force; throw 'Install timed out' }
    if (-not (Test-Path $result) -or (Get-Content $result -Raw).Trim() -ne 'ok') {
        $log=Join-Path $env:LOCALAPPDATA 'MeVR\launcher.log'
        $detail=if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw } else { 'No launcher log.' }
        throw "Packaged installer failed: $detail"
    }
    if ((Get-FileHash "$game\Binaries\d3d9.dll").Hash -ne (Get-FileHash "$pkg\build\game\d3d9.dll").Hash) { throw 'Wrong installed DLL' }
    $stub=@'
param([switch]$Puppet,[switch]$WideFov,[string]$HostExe,[string]$Game)
[IO.File]::WriteAllText($env:MEVR_TEST_PLAY_WITNESS,$Game)
exit 0
'@
    [IO.File]::WriteAllText("$pkg\tools\headset_test.ps1",$stub,[Text.UTF8Encoding]::new($true))
    $env:MEVR_TEST_PLAY_WITNESS=Join-Path $tmp 'play-witness.txt'; $play=Join-Path $tmp 'play-result.txt'
    $p=Start-Process -FilePath "$pkg\MirrorsEdgeVR.exe" -ArgumentList @('--no-network','--test-play','--test-result',"`"$play`"") -PassThru
    if (-not $p.WaitForExit(30000)) { Stop-Process -Id $p.Id -Force; throw 'Play timed out' }
    if (-not (Test-Path $play) -or (Get-Content $play -Raw).Trim() -ne 'ok' -or -not (Test-Path $env:MEVR_TEST_PLAY_WITNESS)) { throw 'Packaged launcher did not reach stub host' }
    $output=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Uninstall -Game $game -DesktopDirectory $desktop -ConfigDir $cfg 2>&1
    if ($LASTEXITCODE -ne 0 -or (Test-Path "$game\Binaries\d3d9.dll")) { throw "Packaged uninstall failed: $output" }
    Write-Host 'PASS ZIP: launcher install, pinned launch to fake host, uninstall'
} finally {
    $env:LOCALAPPDATA=$old.LOCALAPPDATA; $env:USERPROFILE=$old.USERPROFILE; $env:MEVR_TEST_PLAY_WITNESS=$old.MEVR_TEST_PLAY_WITNESS
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
}
