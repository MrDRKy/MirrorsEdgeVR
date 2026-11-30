$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$source=[IO.File]::ReadAllText((Join-Path $root 'launcher-app\Launcher.cs'))
if (-not $source.Contains('--test-live-paint')) { throw 'Live-window paint regression mode is missing' }
Add-Type -AssemblyName System.Drawing
$tmp=Join-Path $env:TEMP ('mevr-live-paint-' + [guid]::NewGuid().ToString('N'))
$old=$env:LOCALAPPDATA
try {
    New-Item -ItemType Directory -Force $tmp | Out-Null
    $env:LOCALAPPDATA=Join-Path $tmp 'local'
    & (Join-Path $root 'launcher-app\build_launcher.ps1') -OutputDirectory $tmp
    foreach($scale in @(1.0,1.5)) {
        $scaleText=$scale.ToString([Globalization.CultureInfo]::InvariantCulture)
        $p=Start-Process -FilePath "$tmp\MirrorsEdgeVR.exe" -ArgumentList @('--no-network','--test-scale',$scaleText,'--test-live-paint',"`"$tmp`"") -PassThru
        if (-not $p.WaitForExit(20000)) { Stop-Process -Id $p.Id -Force; throw 'Live-window paint test timed out' }
        if ($p.ExitCode -ne 0) { throw 'Live-window paint process failed' }
        $initial=New-Object Drawing.Bitmap((Join-Path $tmp 'initial.png'))
        $play=New-Object Drawing.Bitmap((Join-Path $tmp 'play.png'))
        try {
            foreach($img in @($initial,$play)) {
                if ($img.Width -ne [int](1200*$scale) -or $img.Height -ne [int](500*$scale)) { throw 'Unexpected live window dimensions' }
                foreach($point in @(@(55,243),@(435,318),@(450,418),@(725,300))) {
                    $c=$img.GetPixel([int]($point[0]*$scale),[int]($point[1]*$scale)); if($c.R -lt 25 -and $c.G -lt 25 -and $c.B -lt 25) { throw "Black background at $($point -join ',') scale=$scale" }
                }
            }
            $different=0
            for($x=54;$x -lt 474;$x+=2) { for($y=404;$y -lt 434;$y+=2) { $sx=[int]($x*$scale); $sy=[int]($y*$scale); if($initial.GetPixel($sx,$sy).ToArgb() -ne $play.GetPixel($sx,$sy).ToArgb()) { $different++ } } }
            if($different -gt 40) { throw "Checkbox region changed after screen transition ($different pixels; scale=$scale)" }
        } finally { $initial.Dispose(); $play.Dispose() }
    }
    Write-Host 'PASS live paint and Install-to-Play transition at 100% and simulated 150%'
} finally { $env:LOCALAPPDATA=$old; if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force }; if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
