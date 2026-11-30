$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$module=Join-Path $root 'tools\UpdateTransaction.ps1'
if (-not (Test-Path $module)) { throw 'Durable transaction helper is missing' }
$tmp=Join-Path $env:TEMP ('mevr-transaction-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force "$tmp\target", "$tmp\journal" | Out-Null
try {
    $a=Join-Path $tmp 'target\installed.dll'; $b=Join-Path $tmp 'target\new.txt'; $j=Join-Path $tmp 'journal'
    [IO.File]::WriteAllText($a,'before')
    $worker=Join-Path $tmp 'worker.ps1'
    $body=@'
param($Module,$Journal,$Target,$A,$B)
. $Module
Start-MevrTransaction -JournalDirectory $Journal -AllowedRoots @($Target) -Paths @($A,$B)
[IO.File]::WriteAllText($A,'after')
[IO.File]::WriteAllText($B,'created')
Stop-Process -Id $PID -Force
'@
    [IO.File]::WriteAllText($worker,$body,[Text.UTF8Encoding]::new($true))
    $p=Start-Process -FilePath powershell.exe -ArgumentList @('-NoProfile','-NonInteractive','-File',"`"$worker`"",'-Module',"`"$module`"",'-Journal',"`"$j`"",'-Target',"`"$tmp\target`"",'-A',"`"$a`"",'-B',"`"$b`"") -Wait -PassThru
    if ((Get-Content $a -Raw) -ne 'after' -or -not (Test-Path $b)) { throw 'Crash fixture did not mutate target' }
    . $module
    Restore-MevrTransaction -JournalDirectory $j -AllowedRoots @("$tmp\target")
    if ((Get-Content $a -Raw) -ne 'before' -or (Test-Path $b)) { throw 'Interrupted transaction was not restored' }
    $folder=Join-Path $tmp 'target\prior'; New-Item -ItemType Directory -Force $folder | Out-Null
    [IO.File]::WriteAllText("$folder\original.txt",'original')
    $j2=Join-Path $tmp 'journal2'; Start-MevrTransaction -JournalDirectory $j2 -AllowedRoots @("$tmp\target") -Paths @($folder)
    [IO.File]::WriteAllText("$folder\original.txt",'damaged'); [IO.File]::WriteAllText("$folder\extra.txt",'extra')
    Restore-MevrTransaction -JournalDirectory $j2 -AllowedRoots @("$tmp\target")
    if ((Get-Content "$folder\original.txt" -Raw) -ne 'original' -or (Test-Path "$folder\extra.txt")) { throw 'Directory was not restored' }
    $j3=Join-Path $tmp 'journal3'; Start-MevrTransaction -JournalDirectory $j3 -AllowedRoots @("$tmp\target") -Paths @($a)
    [IO.File]::WriteAllText("$j3\backup\0",'tampered'); [IO.File]::WriteAllText($a,'keep')
    $caught=$false; try { Restore-MevrTransaction -JournalDirectory $j3 -AllowedRoots @("$tmp\target") } catch { $caught=$true }
    if (-not $caught -or (Get-Content $a -Raw) -ne 'keep') { throw 'Tampered backup was not rejected safely' }
    $j4=Join-Path $tmp 'journal4'; New-Item -ItemType Directory -Force "$j4\backup\0" | Out-Null
    [IO.File]::WriteAllText("$j4\backup\0\stale.txt",'stale')
    $caught=$false; try { Start-MevrTransaction -JournalDirectory $j4 -AllowedRoots @("$tmp\target") -Paths @($folder) } catch { $caught=$true }
    if (-not $caught -or -not (Test-Path "$j4\backup\0\stale.txt")) { throw 'An incomplete old snapshot was reused' }
    $launcher=Join-Path $tmp 'target\launcher.exe'; [IO.File]::WriteAllText($launcher,'old executable')
    $j5=Join-Path $tmp 'journal5'; Start-MevrTransaction -JournalDirectory $j5 -AllowedRoots @("$tmp\target") -Paths @($launcher)
    [IO.File]::WriteAllText($launcher,'new executable')
    $restoreWorker=Join-Path $tmp 'restore-worker.ps1'
    [IO.File]::WriteAllText($restoreWorker,"param(`$Module,`$Journal,`$Target)`r`n. `$Module`r`nRestore-MevrTransaction -JournalDirectory `$Journal -AllowedRoots @(`$Target)`r`n",[Text.UTF8Encoding]::new($true))
    $barrier=Join-Path $tmp 'restore-barrier.txt'; $oldBarrier=$env:MEVR_TEST_RECOVERY_BARRIER; $env:MEVR_TEST_RECOVERY_BARRIER=$barrier
    try {
        $p=Start-Process powershell.exe -ArgumentList @('-NoProfile','-NonInteractive','-File',"`"$restoreWorker`"",'-Module',"`"$module`"",'-Journal',"`"$j5`"",'-Target',"`"$tmp\target`"") -PassThru
        $deadline=[DateTime]::UtcNow.AddSeconds(15)
        while (-not (Test-Path $barrier) -and -not $p.HasExited -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
        if (-not (Test-Path $barrier)) { throw 'Recovery barrier was not reached' }
        Stop-Process -Id $p.Id -Force; $p.WaitForExit()
    } finally { $env:MEVR_TEST_RECOVERY_BARRIER=$oldBarrier; if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
    if ((Get-Content $launcher -Raw) -ne 'new executable') { throw 'Interrupted recovery damaged executable' }
    Restore-MevrTransaction -JournalDirectory $j5 -AllowedRoots @("$tmp\target")
    if ((Get-Content $launcher -Raw) -ne 'old executable') { throw 'Recovery could not resume' }
    if (@(Get-ChildItem -LiteralPath "$tmp\target" -Filter '.mevr-restore-*' -Force).Count) { throw 'Recovery staging file was not cleaned up' }
    Write-Host 'PASS durable recovery after process termination'
} finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
