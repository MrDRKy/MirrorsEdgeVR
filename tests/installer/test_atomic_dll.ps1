$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$source=[IO.File]::ReadAllText((Join-Path $root 'install.ps1'))
if (-not $source.Contains('MEVR_TEST_ATOMIC_BARRIER')) { throw 'Atomic DLL install test barrier is missing' }
$tmp=Join-Path $env:TEMP ('mevr-atomic-' + [guid]::NewGuid().ToString('N'))
try {
    $game=Join-Path $tmp 'game'; $cfg=Join-Path $tmp 'config'; $backup=Join-Path $tmp 'backup'; $new=Join-Path $tmp 'new.dll'; $barrier=Join-Path $tmp 'barrier.txt'
    New-Item -ItemType Directory -Force "$game\Binaries",$cfg,$backup | Out-Null
    [IO.File]::WriteAllText("$game\Binaries\d3d9.dll",'old dll'); [IO.File]::WriteAllText($new,'new dll')
    $old=$env:MEVR_TEST_ATOMIC_BARRIER; $env:MEVR_TEST_ATOMIC_BARRIER=$barrier
    try {
        $p=Start-Process -FilePath powershell.exe -ArgumentList @('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',"`"$root\install.ps1`"",'-Game',"`"$game`"",'-Dll',"`"$new`"",'-BackupDir',"`"$backup`"",'-ConfigDir',"`"$cfg`"") -PassThru
        $deadline=[DateTime]::UtcNow.AddSeconds(15)
        while (-not (Test-Path $barrier) -and -not $p.HasExited -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
        if (-not (Test-Path $barrier)) { throw 'Installer did not reach atomic replacement barrier' }
        Stop-Process -Id $p.Id -Force; $p.WaitForExit()
        if ((Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'old dll') { throw 'Interrupted staging damaged the installed DLL' }
        $barrier2=Join-Path $tmp 'barrier2.txt'; $env:MEVR_TEST_ATOMIC_BARRIER=$barrier2
        $p=Start-Process -FilePath powershell.exe -ArgumentList @('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',"`"$root\install.ps1`"",'-Game',"`"$game`"",'-Dll',"`"$new`"",'-BackupDir',"`"$backup`"",'-ConfigDir',"`"$cfg`"") -PassThru
        $deadline=[DateTime]::UtcNow.AddSeconds(15)
        while (-not (Test-Path $barrier2) -and -not $p.HasExited -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
        if (-not (Test-Path $barrier2)) { throw 'Second atomic barrier was not reached' }
        [IO.File]::WriteAllText("$game\Binaries\d3d9.dll",'foreign dll'); [IO.File]::WriteAllText("$barrier2.continue",'go')
        if (-not $p.WaitForExit(15000)) { throw 'Installer did not finish conflict test' }
        if ($p.ExitCode -eq 0 -or (Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'foreign dll') { throw 'Concurrent foreign DLL was overwritten' }
    } finally { $env:MEVR_TEST_ATOMIC_BARRIER=$old; if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
    Write-Host 'PASS interrupted DLL staging preserves old DLL'
} finally { if (Test-Path $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
