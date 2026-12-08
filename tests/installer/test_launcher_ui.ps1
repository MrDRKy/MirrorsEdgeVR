param([string]$Output = (Join-Path $env:TEMP ('mevr-launcher-test-' + [guid]::NewGuid().ToString('N'))))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$builder = Join-Path $root 'launcher-app\build_launcher.ps1'
if (-not (Test-Path $builder)) { throw 'Launcher build script is missing' }
New-Item -ItemType Directory -Force $Output | Out-Null
$oldLocal = $env:LOCALAPPDATA
$env:LOCALAPPDATA = Join-Path $Output 'local-data'
& $builder -OutputDirectory $Output
if ($LASTEXITCODE -ne 0) { throw 'Launcher build failed' }
$exe = Join-Path $Output 'MirrorsEdgeVR.exe'
foreach ($screen in 'launcher', 'install') {
    $png = Join-Path $Output "$screen.png"
    $p = Start-Process -FilePath $exe -ArgumentList @('--no-network', '--screenshot', "`"$png`"", '--screen', $screen) -Wait -PassThru
    if ($p.ExitCode -ne 0 -or -not (Test-Path $png)) { throw "Screenshot failed: $screen" }
    $image = [Drawing.Image]::FromFile($png)
    try { if ($image.Width -lt 800 -or $image.Width -le $image.Height * 2) { throw "Unexpected size: $screen" } } finally { $image.Dispose() }
}
$bitmap=New-Object Drawing.Bitmap((Join-Path $Output 'launcher.png'))
try {
    $corner=$bitmap.GetPixel(55,243); $center=$bitmap.GetPixel(200,270)
    if ($corner.R -gt 180 -and $corner.G -lt 80 -and $corner.B -lt 80) { throw 'Primary button corner is rectangular rather than angled' }
    if ($center.R -lt 180 -or $center.G -gt 80 -or $center.B -gt 80) { throw 'Primary button is not red' }
} finally { $bitmap.Dispose() }
$scaled=Join-Path $Output 'scaled.png'
$p=Start-Process -FilePath $exe -ArgumentList @('--no-network','--test-scale','1.5','--screenshot',"`"$scaled`"") -Wait -PassThru
if ($p.ExitCode -ne 0) { throw 'Scaled launcher screenshot failed' }
$bitmap=New-Object Drawing.Bitmap($scaled)
try {
    if ($bitmap.Width -ne 1800 -or $bitmap.Height -ne 750) { throw 'Unexpected scaled window size' }
    $centers=@()
    foreach ($x0 in @(1656,1728)) {
        $ys=New-Object 'System.Collections.Generic.List[int]'
        for($x=$x0;$x -lt $x0+45;$x++) { for($y=20;$y -lt 70;$y++) { $c=$bitmap.GetPixel($x,$y); if($c.R -lt 60 -and $c.G -lt 60 -and $c.B -lt 60) { $ys.Add($y) } } }
        if (-not $ys.Count) { throw 'Window control glyph was not visible' }
        $centers+=((($ys | Measure-Object -Minimum).Minimum + ($ys | Measure-Object -Maximum).Maximum) / 2)
    }
    if ([Math]::Abs($centers[0]-$centers[1]) -gt 2) { throw 'Minimize and close glyphs are not aligned' }
} finally { $bitmap.Dispose() }
New-Item -ItemType Directory -Force (Join-Path $Output 'tools') | Out-Null
Copy-Item (Join-Path $root 'tools\Update-MirrorEdgeVR.ps1') (Join-Path $Output 'tools\Update-MirrorEdgeVR.ps1')
Copy-Item (Join-Path $root 'VERSION') (Join-Path $Output 'VERSION')
$feed = Join-Path $Output 'feed.json'; $state = Join-Path $Output 'state.txt'; $png = Join-Path $Output 'update.png'
[IO.File]::WriteAllText($feed, '[{"tag_name":"v9.9.9-beta","draft":false}]')
$p=Start-Process -FilePath $exe -ArgumentList @('--no-network','--feed',"`"$feed`"",'--state-result',"`"$state`"",'--screenshot',"`"$png`"") -Wait -PassThru
if ($p.ExitCode -ne 0 -or (Get-Content $state -Raw) -ne 'Update to v9.9.9-beta') { throw 'Update available state was not rendered' }
$slow=Join-Path $Output 'tools\Update-MirrorEdgeVR.ps1'
[IO.File]::WriteAllText($slow,'param([switch]$Check,[string]$FeedOverride); Start-Sleep -Seconds 10',[Text.UTF8Encoding]::new($true))
$watch=[Diagnostics.Stopwatch]::StartNew()
$p=Start-Process -FilePath $exe -ArgumentList @('--no-network','--feed',"`"$feed`"",'--state-result',"`"$state`"",'--screenshot',"`"$png`"") -Wait -PassThru
$watch.Stop()
if ($p.ExitCode -ne 0 -or $watch.Elapsed.TotalSeconds -gt 6 -or (Get-Content $state -Raw) -ne 'Check for updates') { throw 'Slow update check did not time out safely' }
$game = Join-Path $Output 'fake game with spaces'
New-Item -ItemType Directory -Force (Join-Path $game 'Binaries') | Out-Null
[IO.File]::WriteAllText((Join-Path $game 'Binaries\MirrorsEdge.exe'), '')
$witness = Join-Path $Output 'invocation.json'
$fake = @'
param([switch]$Install, [string]$Game, [string]$DesktopDirectory, [string]$ConfigDir)
@{ Install = $Install.IsPresent; Game = $Game } | ConvertTo-Json | Set-Content -LiteralPath $env:MEVR_UI_WITNESS -Encoding UTF8
exit 0
'@
[IO.File]::WriteAllText((Join-Path $Output 'installed_vr.ps1'), $fake, [Text.UTF8Encoding]::new($true))
$oldWitness = $env:MEVR_UI_WITNESS
try {
    $env:MEVR_UI_WITNESS = $witness
    $desk=Join-Path $Output 'desktop'; $cfg=Join-Path $Output 'config'
    New-Item -ItemType Directory -Force $desk, $cfg | Out-Null
    $p = Start-Process -FilePath $exe -ArgumentList @('--no-network', '--test-install', "`"$game`"", '--test-desktop', "`"$desk`"", '--test-config', "`"$cfg`"") -Wait -PassThru
    if ($p.ExitCode -ne 0 -or -not (Test-Path $witness)) { throw 'Installer invocation failed' }
    $call = Get-Content -LiteralPath $witness -Raw | ConvertFrom-Json
    if (-not $call.Install -or $call.Game -ne $game) { throw 'Installer received incorrect arguments' }
} finally { $env:MEVR_UI_WITNESS = $oldWitness; $env:LOCALAPPDATA = $oldLocal }
Write-Host "PASS launcher build and two screens: $Output"
