$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$module=Join-Path $root 'tools\UpdateChild.ps1'
if (-not (Test-Path $module)) { throw 'Guarded child-process helper is missing' }
$tmp=Join-Path $env:TEMP ('mevr-child-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $tmp | Out-Null
try {
    $child=Join-Path $tmp 'child.ps1'; $worker=Join-Path $tmp 'worker.ps1'; $witness=Join-Path $tmp 'pid.txt'
    [IO.File]::WriteAllText($child,'param($Witness); [IO.File]::WriteAllText($Witness,[string]$PID); Start-Sleep -Seconds 30',[Text.UTF8Encoding]::new($true))
    $body=@'
param($Module,$Child,$Witness)
. $Module
Invoke-MevrGuardedProcess -Executable (Join-Path $env:WINDIR 'System32\WindowsPowerShell\v1.0\powershell.exe') -Arguments @('-NoProfile','-NonInteractive','-File',$Child,$Witness)
'@
    [IO.File]::WriteAllText($worker,$body,[Text.UTF8Encoding]::new($true))
    $p=Start-Process powershell.exe -WindowStyle Hidden -ArgumentList @('-NoProfile','-NonInteractive','-File',"`"$worker`"",'-Module',"`"$module`"",'-Child',"`"$child`"",'-Witness',"`"$witness`"") -PassThru
    $deadline=[DateTime]::UtcNow.AddSeconds(15)
    while (-not (Test-Path $witness) -and -not $p.HasExited -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
    if (-not (Test-Path $witness)) { throw 'Guarded child did not start' }
    $childId=[int](Get-Content $witness -Raw)
    Stop-Process -Id $p.Id -Force; $p.WaitForExit()
    $deadline=[DateTime]::UtcNow.AddSeconds(10)
    while ((Get-Process -Id $childId -ErrorAction SilentlyContinue) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
    if (Get-Process -Id $childId -ErrorAction SilentlyContinue) { throw 'Child survived its updater parent' }
    Write-Host 'PASS guarded child terminates when updater dies'
} finally {
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    if ($childId -and (Get-Process -Id $childId -ErrorAction SilentlyContinue)) { Stop-Process -Id $childId -Force }
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
}
