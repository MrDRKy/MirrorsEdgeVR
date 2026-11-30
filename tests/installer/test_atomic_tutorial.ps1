$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not ([IO.File]::ReadAllText((Join-Path $root 'install.ps1'))).Contains('MEVR_TEST_TUTORIAL_BARRIER')) { throw 'Atomic tutorial staging is missing' }
$tmp=Join-Path $env:TEMP ('mevr-tutorial-atomic-' + [guid]::NewGuid().ToString('N'))
try {
    $game=Join-Path $tmp 'game'; $cfg=Join-Path $tmp 'config'; $backup=Join-Path $tmp 'backup'; $dll=Join-Path $tmp 'source.dll'; $barrier=Join-Path $tmp 'barrier'
    $dir=Join-Path $game 'TdGame\Localization\INT'; New-Item -ItemType Directory -Force "$game\Binaries",$cfg,$backup,$dir | Out-Null
    $path=Join-Path $dir 'TdGameUI.int'; $before="[TdTutorialMessages]`r`nButtonTestJump=Press jump`r`n[TdButtonCallouts]`r`nAccept=<StringAliasMap:Accept>SELECT`r`n"
    [IO.File]::WriteAllText($path,$before); [IO.File]::WriteAllText($dll,'fake dll')
    $old=$env:MEVR_TEST_TUTORIAL_BARRIER; $env:MEVR_TEST_TUTORIAL_BARRIER=$barrier
    try {
        $p=Start-Process powershell.exe -ArgumentList @('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',"`"$root\install.ps1`"",'-Game',"`"$game`"",'-Dll',"`"$dll`"",'-BackupDir',"`"$backup`"",'-ConfigDir',"`"$cfg`"") -PassThru
        $deadline=[DateTime]::UtcNow.AddSeconds(15)
        while (-not (Test-Path $barrier) -and -not $p.HasExited -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
        if (-not (Test-Path $barrier)) { throw 'Tutorial barrier was not reached' }
        Stop-Process -Id $p.Id -Force; $p.WaitForExit()
        if ([IO.File]::ReadAllText($path) -cne $before) { throw 'Interrupted tutorial staging changed the original' }
    } finally { $env:MEVR_TEST_TUTORIAL_BARRIER=$old; if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
    Write-Host 'PASS interrupted tutorial staging preserves original text'
} finally { if (Test-Path $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
