param([Parameter(Mandatory)][string]$Zip)
$ErrorActionPreference='Stop'
$tmp=Join-Path $env:TEMP ('mevr-profile-upgrade-'+[guid]::NewGuid().ToString('N'))
$old=@{LOCALAPPDATA=$env:LOCALAPPDATA; USERPROFILE=$env:USERPROFILE}
try {
    $pkg=Join-Path $tmp 'pkg'; $game=Join-Path $tmp 'game'; $desk=Join-Path $tmp 'desktop'; $cfg=Join-Path $tmp 'cfg'
    New-Item -ItemType Directory -Force $pkg,"$game\Binaries",$desk,$cfg | Out-Null
    Expand-Archive -LiteralPath $Zip -DestinationPath $pkg
    [IO.File]::WriteAllText("$game\Binaries\MirrorsEdge.exe",'fake game')
    $env:LOCALAPPDATA=Join-Path $tmp 'local'; $env:USERPROFILE=Join-Path $tmp 'profile'
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Install -Game $game -DesktopDirectory $desk -ConfigDir $cfg 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Install failed: $out" }
    $profile=Join-Path $env:LOCALAPPDATA 'MeVR'
    [IO.File]::WriteAllText("$profile\menu_host.txt","host.hands = 1`nhost.haptic_amp = 170`n")
    [IO.File]::WriteAllText("$profile\params_live.txt","arms.length_pct = 125`n")
    [IO.File]::WriteAllText("$pkg\tools\headset_test.ps1",'param([switch]$Puppet,[switch]$WideFov,$HostExe,$Game); exit 0')
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Launch failed: $out" }
    $hostText=[IO.File]::ReadAllText("$profile\menu_host.txt"); $params=[IO.File]::ReadAllText("$profile\params_live.txt")
    if ($hostText -notmatch '(?m)^host\.hands\s*=\s*0\s*$' -or $hostText -notmatch 'host\.haptic_amp\s*=\s*170' -or $params -notmatch 'arms.length_pct\s*=\s*125' -or $params -notmatch 'hands.offF_cm\s*=\s*-6\.5') { throw 'Existing profile was not migrated safely' }
    if (-not (Test-Path "$profile\menu_host.txt.pre-013")) { throw 'Missing profile backup' }
    [IO.File]::WriteAllText("$profile\menu_host.txt","host.hands = 1`n")
    $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" 2>&1
    if ($LASTEXITCODE -ne 0 -or ([IO.File]::ReadAllText("$profile\menu_host.txt")) -notmatch 'host.hands = 1') { throw 'Migration repeated or launch failed' }
    Write-Host 'PASS existing profile migration, backup and one-time choice'
} finally {
    $env:LOCALAPPDATA=$old.LOCALAPPDATA; $env:USERPROFILE=$old.USERPROFILE
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
}
