$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$tmp=Join-Path $env:TEMP ('mevr-layout-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $tmp | Out-Null
$old=$env:LOCALAPPDATA
try {
    $env:LOCALAPPDATA=Join-Path $tmp 'local'
    & (Join-Path $root 'launcher-app\build_launcher.ps1') -OutputDirectory $tmp
    function Check-Control($layout,[string]$text,[int[]]$expected,[int]$tolerance=5) {
        $matches=@($layout | Where-Object { $_.text -ceq $text })
        if ($matches.Count -ne 1) { throw "Expected one control: $text" }
        $c=$matches[0]; $actual=@($c.x,$c.y,$c.width,$c.height)
        for($i=0;$i -lt 4;$i++) { if ([Math]::Abs([int]$actual[$i]-$expected[$i]) -gt $tolerance) { throw "Layout mismatch for $text : $($actual -join ',') expected $($expected -join ',')" } }
    }
    foreach($screen in 'launcher','install') {
        $layout=Join-Path $tmp "$screen.json"; $png=Join-Path $tmp "$screen.png"
        $p=Start-Process -FilePath "$tmp\MirrorsEdgeVR.exe" -ArgumentList @('--no-network','--screen',$screen,'--layout-result',"`"$layout`"",'--screenshot',"`"$png`"") -PassThru -Wait
        if ($p.ExitCode -ne 0 -or -not (Test-Path $layout)) { throw "Layout export missing for $screen" }
        $items=@((Get-Content $layout -Raw | ConvertFrom-Json) | ForEach-Object { $_ })
        if ($screen -eq 'launcher') {
            Check-Control $items "Mirror's Edge VR" @(246,84,610,64)
            Check-Control $items 'by MrDRKy' @(246,148,390,40)
            Check-Control $items 'INSTALL' @(54,242,382,78)
            Check-Control $items 'Check for updates' @(54,345,217,39)
            Check-Control $items 'Check for updates on launch' @(54,404,420,30)
            Check-Control $items 'Support My Vision for VR' @(731,305,285,32)
            Check-Control $items "Boosty`nFollow my work and`nbecome a supporter" @(733,345,140,65)
            Check-Control $items "Lava.top`nMake a one-time`ndonation" @(880,345,132,65)
        } else {
            Check-Control $items "Mirror's Edge VR" @(232,47,610,64)
            Check-Control $items 'by MrDRKy' @(232,111,390,40)
            Check-Control $items "Install Mirror's Edge VR" @(50,186,520,62)
            Check-Control $items 'INSTALL' @(40,366,392,62)
            Check-Control $items "Choose your Mirror's Edge game folder" @(50,269,510,28)
        }
    }
    Write-Host 'PASS launcher and installer reference geometry'
} finally { $env:LOCALAPPDATA=$old; if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
