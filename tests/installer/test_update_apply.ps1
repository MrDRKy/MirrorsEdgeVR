$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$tmp=Join-Path $env:TEMP ('mevr-update-' + [guid]::NewGuid().ToString('N'))
$old=@{ LOCALAPPDATA=$env:LOCALAPPDATA; USERPROFILE=$env:USERPROFILE }
try {
    $pkg=Join-Path $tmp 'package'; $payload=Join-Path $tmp 'payload'; $game=Join-Path $tmp 'game'; $desktop=Join-Path $tmp 'desktop'; $cfg=Join-Path $tmp 'config'
    New-Item -ItemType Directory -Force "$pkg\tools", "$pkg\build\game", "$pkg\build\host", "$payload\tools", "$payload\build\game", "$payload\build\host", "$game\Binaries", $desktop, $cfg | Out-Null
    $env:LOCALAPPDATA=Join-Path $tmp 'local'; $env:USERPROFILE=Join-Path $tmp 'profile'
    foreach ($dest in $pkg,$payload) {
        foreach ($file in 'installed_vr.ps1','install.ps1','Launch-MirrorEdgeVR.cmd') { Copy-Item -LiteralPath (Join-Path $root $file) -Destination $dest }
        foreach ($file in 'pair_check.ps1','Find-MirrorsEdge.ps1','VrTutorialText.ps1','Update-MirrorEdgeVR.ps1','UpdateApply.ps1','UpdateTransaction.ps1','UpdateZipSafety.ps1','UpdateChild.ps1') { Copy-Item -LiteralPath (Join-Path $root "tools\$file") -Destination "$dest\tools" }
    }
    & (Join-Path $root 'launcher-app\build_launcher.ps1') -OutputDirectory $pkg
    Copy-Item -LiteralPath "$pkg\MirrorsEdgeVR.exe" -Destination "$payload\MirrorsEdgeVR.exe"
    [IO.File]::WriteAllText("$pkg\VERSION",'0.1.0-beta'); [IO.File]::WriteAllText("$payload\VERSION",'0.1.1-beta')
    [IO.File]::WriteAllText("$pkg\build\game\d3d9.dll",'old dll'); [IO.File]::WriteAllText("$pkg\build\host\mevr_host.exe",'old host')
    [IO.File]::WriteAllText("$payload\build\game\d3d9.dll",'new dll'); [IO.File]::WriteAllText("$payload\build\host\mevr_host.exe",'new host')
    [IO.File]::WriteAllText("$game\Binaries\MirrorsEdge.exe",'fake game')
    New-Item -ItemType Directory -Force "$game\TdGame\Localization\INT" | Out-Null
    $tutorial="$game\TdGame\Localization\INT\TdGameUI.int"
    [IO.File]::WriteAllText($tutorial,"[TdTutorialMessages]`r`nButtonTestJump=Press jump`r`n[TdButtonCallouts]`r`nAccept=<StringAliasMap:Accept>SELECT`r`n")
    $install=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Install -Game $game -DesktopDirectory $desktop -ConfigDir $cfg
    if ($LASTEXITCODE -ne 0) { throw "Fixture installation failed: $install" }
    [IO.File]::AppendAllText($tutorial,"`r`n[UserCustom]`r`nPersonalSetting=keep`r`n")
    $oldTutorial=[IO.File]::ReadAllText($tutorial)
    [IO.File]::AppendAllText("$payload\tools\VrTutorialText.ps1", "`r`nfunction Convert-VrMenuCallouts([string]`$Text) { return `$Text.Replace('SELECT','SELECT UPDATED') }`r`n",[Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText("$pkg\build\installed-vr\user.ini",'calibration')
    $savedGamePath=Join-Path $env:LOCALAPPDATA 'MeVR\game_path.txt'; [IO.File]::WriteAllText($savedGamePath,'user-selected path')
    $other=Join-Path $tmp 'user-shortcut-target.cmd'; [IO.File]::WriteAllText($other,'other')
    $shortcutPath=Join-Path $desktop "Mirror's Edge VR.lnk"; $shortcut=(New-Object -ComObject WScript.Shell).CreateShortcut($shortcutPath); $shortcut.TargetPath=$other; $shortcut.Save()
    New-Item -ItemType Directory -Force "$pkg\previous" | Out-Null
    [IO.File]::WriteAllText("$pkg\previous\sentinel.txt",'earlier backup')
    $zip=Join-Path $tmp 'MirrorsEdgeVR-v0.1.1-beta.zip'; Compress-Archive -Path "$payload\*" -DestinationPath $zip
    $sha="$zip.sha256"; [IO.File]::WriteAllText($sha,((Get-FileHash $zip -Algorithm SHA256).Hash + '  ' + (Split-Path $zip -Leaf)))
    $feed=Join-Path $tmp 'feed.json'
    @(@{tag_name='v0.1.1-beta';draft=$false;assets=@(@{name=(Split-Path $zip -Leaf);browser_download_url=$zip},@{name=(Split-Path $sha -Leaf);browser_download_url=$sha})}) | ConvertTo-Json -Depth 5 | Set-Content $feed -Encoding UTF8
    function Run-Apply([string[]]$Extra) {
        $prior=$ErrorActionPreference; $ErrorActionPreference='Continue'
        try { $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\tools\Update-MirrorEdgeVR.ps1" -Apply -FeedOverride $feed -TestConfigDir $cfg -TestDesktopDirectory $desktop @Extra 2>&1; return @{ Code=$LASTEXITCODE; Output=($out -join "`n") } } finally { $ErrorActionPreference=$prior }
    }
    function Check-Old([string]$label) {
        if ((Get-Content "$pkg\VERSION" -Raw).Trim() -ne '0.1.0-beta' -or (Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'old dll' -or (Get-Content "$pkg\previous\sentinel.txt" -Raw) -ne 'earlier backup' -or (Get-Content "$pkg\build\installed-vr\user.ini" -Raw) -ne 'calibration' -or (Get-Content $savedGamePath -Raw) -ne 'user-selected path') { throw "$label did not preserve the old installation" }
        if ([IO.File]::ReadAllText($tutorial) -cne $oldTutorial) { throw "$label did not restore tutorial text" }
        if ((New-Object -ComObject WScript.Shell).CreateShortcut($shortcutPath).TargetPath -ne $other) { throw "$label changed the user's shortcut" }
    }
    $correctHash=[IO.File]::ReadAllText($sha); [IO.File]::WriteAllText($sha,('0'*64))
    $r=Run-Apply @(); if ($r.Code -eq 0) { throw 'Incorrect checksum accepted' }; Check-Old 'Bad checksum'
    [IO.File]::WriteAllText($sha,$correctHash)
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $z=[IO.Compression.ZipFile]::Open($zip,[IO.Compression.ZipArchiveMode]::Update)
    try { $null=$z.CreateEntry('mevr.ini') } finally { $z.Dispose() }
    [IO.File]::WriteAllText($sha,((Get-FileHash $zip -Algorithm SHA256).Hash + '  ' + (Split-Path $zip -Leaf)))
    $r=Run-Apply @(); if ($r.Code -eq 0) { throw 'Unmanaged config in ZIP accepted' }; Check-Old 'Unmanaged ZIP content'
    $z=[IO.Compression.ZipFile]::Open($zip,[IO.Compression.ZipArchiveMode]::Update)
    try { $z.GetEntry('mevr.ini').Delete() } finally { $z.Dispose() }
    [IO.File]::WriteAllText($sha,((Get-FileHash $zip -Algorithm SHA256).Hash + '  ' + (Split-Path $zip -Leaf)))
    $gameHandle=[IO.File]::Open("$game\Binaries\MirrorsEdge.exe",[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    try { $r=Run-Apply @(); if ($r.Code -eq 0) { throw 'Update accepted an in-use game executable' } } finally { $gameHandle.Dispose() }
    Check-Old 'In-use executable'
    [IO.File]::WriteAllText("$game\Binaries\d3d9.dll",'foreign')
    $r=Run-Apply @(); if ($r.Code -eq 0 -or (Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'foreign') { throw 'Foreign DLL not protected' }
    [IO.File]::WriteAllText("$game\Binaries\d3d9.dll",'old dll')
    foreach ($fault in 'FailAfterFirstFile','FailAfterInstall') {
        $r=Run-Apply @('-TestFault',$fault); if ($r.Code -eq 0) { throw "Fault $fault was not detected" }; Check-Old $fault
    }
    $atomicBarrier=Join-Path $tmp 'atomic-barrier.txt'; $oldBarrier=$env:MEVR_TEST_ATOMIC_BARRIER; $env:MEVR_TEST_ATOMIC_BARRIER=$atomicBarrier
    try {
        $up=Start-Process powershell.exe -WindowStyle Hidden -ArgumentList @('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',"`"$pkg\tools\Update-MirrorEdgeVR.ps1`"",'-Apply','-FeedOverride',"`"$feed`"",'-TestConfigDir',"`"$cfg`"",'-TestDesktopDirectory',"`"$desktop`"") -PassThru
        $deadline=[DateTime]::UtcNow.AddSeconds(25)
        while (-not (Test-Path $atomicBarrier) -and -not $up.HasExited -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
        if (-not (Test-Path $atomicBarrier)) { throw 'Update did not reach DLL staging barrier' }
        $children=@(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($up.Id)" | Where-Object { $_.Name -ieq 'powershell.exe' } | Select-Object -ExpandProperty ProcessId)
        if ($children.Count -ne 1) { throw "Expected exactly one guarded installer child, got $($children.Count): $($children -join ',')" }
        Stop-Process -Id $up.Id -Force; $up.WaitForExit()
        $deadline=[DateTime]::UtcNow.AddSeconds(10)
        while ((Get-Process -Id $children[0] -ErrorAction SilentlyContinue) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
        if (Get-Process -Id $children[0] -ErrorAction SilentlyContinue) { throw 'Installer survived updater termination' }
    } finally { $env:MEVR_TEST_ATOMIC_BARRIER=$oldBarrier; if ($up -and -not $up.HasExited) { Stop-Process -Id $up.Id -Force }; foreach ($child in $children) { Stop-Process -Id $child -Force -ErrorAction SilentlyContinue } }
    . (Join-Path $pkg 'tools\UpdateApply.ps1'); $stagingJournal=Get-MevrJournalDirectory $pkg
    & powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$stagingJournal\runtime\Update-MirrorEdgeVR.ps1" -Recover -Root $pkg
    if ($LASTEXITCODE -ne 0) { throw 'Recovery after interrupted DLL staging failed' }
    Check-Old 'DLL staging crash'
    if (@(Get-ChildItem "$game\Binaries" -Filter 'd3d9.dll.mevr-incoming-*' -Force).Count) { throw 'Interrupted DLL staging was not cleaned up' }
    $r=Run-Apply @('-TestFault','CrashAfterFirstFile'); if ($r.Code -eq 0) { throw 'Crash was not injected' }
    . (Join-Path $pkg 'tools\UpdateApply.ps1')
    $journal=Get-MevrJournalDirectory $pkg
    $bootstrap=Join-Path $journal 'runtime\Update-MirrorEdgeVR.ps1'
    $prior=$ErrorActionPreference; $ErrorActionPreference='Continue'
    try { $fallback=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" 2>&1; $fallbackCode=$LASTEXITCODE } finally { $ErrorActionPreference=$prior }
    if ($fallbackCode -eq 0 -or ($fallback -join ' ') -notmatch 'interrupted update') { throw 'Fallback launch did not block during recovery' }
    [IO.File]::WriteAllText("$game\Binaries\d3d9.dll",'foreign after crash')
    $prior=$ErrorActionPreference; $ErrorActionPreference='Continue'
    try { $ignored=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $bootstrap -Recover -Root $pkg 2>&1; $recoverCode=$LASTEXITCODE } finally { $ErrorActionPreference=$prior }
    if ($recoverCode -eq 0 -or (Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'foreign after crash') { throw 'Recovery overwrote a foreign DLL' }
    [IO.File]::WriteAllText("$game\Binaries\d3d9.dll",'old dll')
    [IO.File]::WriteAllText($tutorial,'user localization after crash')
    $prior=$ErrorActionPreference; $ErrorActionPreference='Continue'
    try { $ignored=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $bootstrap -Recover -Root $pkg 2>&1; $recoverCode=$LASTEXITCODE } finally { $ErrorActionPreference=$prior }
    if ($recoverCode -eq 0 -or (Get-Content $tutorial -Raw) -ne 'user localization after crash') { throw 'Recovery overwrote changed localization' }
    [IO.File]::WriteAllText($tutorial,$oldTutorial)
    $tutorialBackup="$tutorial.mevr-backup"; $oldBackup=[IO.File]::ReadAllBytes($tutorialBackup)
    [IO.File]::WriteAllText($tutorialBackup,'user backup after crash')
    $prior=$ErrorActionPreference; $ErrorActionPreference='Continue'
    try { $ignored=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $bootstrap -Recover -Root $pkg 2>&1; $recoverCode=$LASTEXITCODE } finally { $ErrorActionPreference=$prior }
    if ($recoverCode -eq 0 -or (Get-Content $tutorialBackup -Raw) -ne 'user backup after crash') { throw 'Recovery overwrote changed localization backup' }
    [IO.File]::WriteAllBytes($tutorialBackup,$oldBackup)
    [IO.File]::WriteAllText("$cfg\TdEngine.ini",'settings changed after crash')
    [IO.File]::WriteAllText("$pkg\build\installed-vr\user.ini",'calibration changed after crash')
    $recoveryResult=Join-Path $tmp 'recovery-result.txt'
    $recoveryUi=Start-Process -FilePath "$pkg\MirrorsEdgeVR.exe" -ArgumentList @('--no-network','--test-recovery',"`"$recoveryResult`"") -PassThru
    if (-not $recoveryUi.WaitForExit(15000)) { Stop-Process -Id $recoveryUi.Id -Force; throw 'Launcher did not exit for recovery' }
    $deadline=[DateTime]::UtcNow.AddSeconds(30)
    while (-not (Test-Path $recoveryResult) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 200 }
    if (-not (Test-Path $recoveryResult) -or (Get-Content $recoveryResult -Raw) -ne 'ok') { throw "Automatic recovery after crash failed: $(if (Test-Path $recoveryResult) { Get-Content $recoveryResult -Raw })" }
    if ((Get-Content "$cfg\TdEngine.ini" -Raw) -ne 'settings changed after crash' -or (Get-Content "$pkg\build\installed-vr\user.ini" -Raw) -ne 'calibration changed after crash') { throw 'Recovery overwrote user changes made after the crash' }
    [IO.File]::WriteAllText("$pkg\build\installed-vr\user.ini",'calibration'); Check-Old 'Crash recovery'
    $uiResult=Join-Path $tmp 'ui-update-result.txt'
    $ui=Start-Process -FilePath "$pkg\MirrorsEdgeVR.exe" -ArgumentList @('--no-network','--test-update','--feed',"`"$feed`"",'--test-config',"`"$cfg`"",'--test-desktop',"`"$desktop`"",'--test-result',"`"$uiResult`"") -PassThru
    if (-not $ui.WaitForExit(15000)) { Stop-Process -Id $ui.Id -Force; throw 'Launcher did not close for update' }
    $deadline=[DateTime]::UtcNow.AddSeconds(30)
    while (-not (Test-Path $uiResult) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 200 }
    if (-not (Test-Path $uiResult) -or (Get-Content $uiResult -Raw) -ne 'ok') { throw 'Launcher update process did not complete' }
    if ((Get-Content "$pkg\VERSION" -Raw).Trim() -ne '0.1.1-beta') { throw 'Version not updated' }
    if ((Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'new dll') { throw 'New DLL was not installed' }
    if ((Get-Content "$pkg\build\installed-vr\user.ini" -Raw) -ne 'calibration') { throw 'User data changed' }
    if ((Get-Content "$cfg\TdEngine.ini" -Raw) -ne 'settings changed after crash') { throw 'Game settings changed during update' }
    if (-not ([IO.File]::ReadAllText($tutorial)).Contains('SELECT UPDATED') -or -not ([IO.File]::ReadAllText($tutorial)).Contains('PersonalSetting=keep')) { throw 'Updated tutorial text or unrelated custom content was not preserved' }
    if ((Get-Content $savedGamePath -Raw) -ne 'user-selected path' -or (New-Object -ComObject WScript.Shell).CreateShortcut($shortcutPath).TargetPath -ne $other) { throw 'Update changed the user path or shortcut' }
    if ((Get-Content "$pkg\previous\build\game\d3d9.dll" -Raw) -ne 'old dll') { throw 'Previous pair was not preserved' }
    $r=Run-Apply @(); if ($r.Code -ne 0 -or (Get-Content "$pkg\previous\build\game\d3d9.dll" -Raw) -ne 'old dll') { throw 'Current version changed the installation' }
    Write-Host 'PASS local update with real installer and data preservation'
} finally {
    $env:LOCALAPPDATA=$old.LOCALAPPDATA; $env:USERPROFILE=$old.USERPROFILE
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
}
