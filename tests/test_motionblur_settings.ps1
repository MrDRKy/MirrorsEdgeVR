$ErrorActionPreference='Stop'
$source=Join-Path $PSScriptRoot '..\tools\headset_test.ps1'
$tokens=$null; $errors=$null
$ast=[Management.Automation.Language.Parser]::ParseFile($source,[ref]$tokens,[ref]$errors)
if($errors.Count) { throw 'Launcher script did not parse' }
foreach($name in @('Apply-MeSettings','Restore-MeSettings')) {
    $fn=$ast.Find({param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $name},$true)
    if(-not $fn) { throw "Missing function $name" }
    $body=$fn.Extent.Text
    if($name -eq 'Apply-MeSettings') {
        $body=[regex]::Replace($body,'(?m)^    \$ini = Join-Path .*$', '    $ini = $script:testIni',1)
        if($body -notmatch '\$ini = \$script:testIni') { throw 'Failed to isolate ini path' }
    }
    Invoke-Expression $body
}
$dir=Join-Path $env:TEMP ('mevr-blur-test-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $dir | Out-Null
$script:testIni=Join-Path $dir 'TdEngine.ini'; $priorKeep=$env:MEVR_KEEP_SETTINGS
try {
    Remove-Item Env:MEVR_KEEP_SETTINGS -ErrorAction SilentlyContinue
    $original="[Other]`r`nMotionBlur=True`r`n[SystemSettings]`r`nResX=1920`r`nResY=1080`r`nFullscreen=True`r`nTdMotionBlur=True`r`nTdMotionBlur=True`r`nDepthOfField=True`r`nDepthOfField=True`r`n[Next]`r`nOther=1`r`n"
    [IO.File]::WriteAllText($script:testIni,$original,[Text.Encoding]::ASCII)
    Apply-MeSettings
    $result=[IO.File]::ReadAllText($script:testIni)
    $section=[regex]::Match($result,'(?ms)^\[SystemSettings\]\r?\n(.*?)(?=^\[|\z)').Groups[1].Value
    if($section -notmatch '(?im)^DepthOfField=False\r?$') { throw 'DepthOfField must be disabled in VR settings' }
    if(([regex]::Matches($section,'(?im)^DepthOfField=False\r?$')).Count -ne 2) { throw 'All DepthOfField values must be disabled' }
    if($section -notmatch '(?im)^MotionBlur=false\r?$') { throw 'Missing MotionBlur=false in SystemSettings' }
    if(([regex]::Matches($section,'(?im)^TdMotionBlur=False\r?$')).Count -ne 2) { throw 'All TdMotionBlur values must be disabled' }
    if($result -notmatch '(?ms)^\[Other\]\r?\nMotionBlur=True\r?$') { throw 'Unrelated section was modified' }
    Restore-MeSettings
    if([IO.File]::ReadAllText($script:testIni) -cne $original) { throw 'Original ini was not restored' }
    $original="[SystemSettings]`nResX=1920`nResY=1080`nFullscreen=True`n motionblur = true`n[Other]`nMotionBlur=True`n[SystemSettings]`ntdmotionblur=true`n"
    [IO.File]::WriteAllText($script:testIni,$original,[Text.Encoding]::ASCII)
    Apply-MeSettings
    $result=[IO.File]::ReadAllText($script:testIni)
    $sections=[regex]::Matches($result,'(?ims)^\[SystemSettings\]\r?\n(.*?)(?=^\[|\z)')
    if($sections.Count -ne 2) { throw 'SystemSettings sections were not preserved' }
    foreach($part in $sections) { if($part.Value -notmatch '(?im)^MotionBlur=false\r?$' -or $part.Value -notmatch '(?im)^TdMotionBlur=False\r?$' -or $part.Value -notmatch '(?im)^DepthOfField=False\r?$') { throw 'Duplicate SystemSettings sections not handled' } }
    if($result -notmatch '(?ms)^\[Other\]\nMotionBlur=True$') { throw 'Different section changed' }
    Restore-MeSettings
    if([IO.File]::ReadAllText($script:testIni) -cne $original) { throw 'LF ini was not restored' }
    # [IniVersion] must match this install, otherwise the game rebuilds the whole file from defaults.
    $Game=Join-Path $dir 'game'; New-Item -ItemType Directory -Force "$Game\Engine\Config","$Game\TdGame\Config" | Out-Null
    foreach($rel in @('Engine\Config\BaseEngine.ini','TdGame\Config\DefaultEngine.ini')) { [IO.File]::WriteAllText("$Game\$rel",'x') }
    (Get-Item "$Game\Engine\Config\BaseEngine.ini").LastWriteTimeUtc=[DateTime]::new(2026,11,1,10,0,20,[DateTimeKind]::Utc)
    (Get-Item "$Game\TdGame\Config\DefaultEngine.ini").LastWriteTimeUtc=[DateTime]::new(2026,11,1,10,0,29,[DateTimeKind]::Utc)
    $v0=([DateTimeOffset][DateTime]::new(2026,11,1,10,0,20,[DateTimeKind]::Utc)).ToUnixTimeSeconds(); $v1=$v0+9
    $original="[SystemSettings]`r`nTdMotionBlur=True`r`n[IniVersion]`r`n0=1645179603.000000`r`n1=1645179598.000000`r`n[AppCompat]`r`nMeasuredCPUScore=1.0`r`n"
    [IO.File]::WriteAllText($script:testIni,$original,[Text.Encoding]::ASCII)
    Apply-MeSettings
    $result=[IO.File]::ReadAllText($script:testIni)
    if($result -notmatch "(?m)^\[IniVersion\]\r?\n0=$v0\.000000\r?\n1=$v1\.000000\r?\n\[AppCompat\]") { throw "IniVersion was not synced: $result" }
    if($result -match '1645179603') { throw 'Old IniVersion left behind' }
    Restore-MeSettings
    [IO.File]::WriteAllText($script:testIni,"[SystemSettings]`r`nResX=1920`r`n",[Text.Encoding]::ASCII)
    Apply-MeSettings
    if(([IO.File]::ReadAllText($script:testIni)) -notmatch "(?m)^\[IniVersion\]\r?\n0=$v0\.000000\r?\n1=$v1\.000000") { throw 'Missing IniVersion section was not added' }
    Restore-MeSettings
    Remove-Variable Game
    # No ini at all: a temporary one is created for the run and removed afterwards.
    Remove-Item -LiteralPath $script:testIni -Force; $script:MeIniCreated=$false
    Apply-MeSettings
    $created=[IO.File]::ReadAllText($script:testIni)
    if($created -notmatch '(?im)^DepthOfField=False\r?$') { throw 'Missing ini must disable depth of field' }
    if($created -notmatch '(?im)^MotionBlur=false?$' -or $created -notmatch '(?im)^TdMotionBlur=False?$') { throw 'Missing ini was not created with blur off' }
    Restore-MeSettings
    if(Test-Path -LiteralPath $script:testIni) { throw 'Temporary ini was not removed' }
    $script:MeIniCreated=$false
    $original="[SystemSettings]`r`nResX=1280`r`nResY=720`r`nFullscreen=False`r`nMotionBlur=True`r`nTdMotionBlur=True`r`nDepthOfField=True`r`n"
    [IO.File]::WriteAllText($script:testIni,$original,[Text.Encoding]::ASCII)
    $env:MEVR_KEEP_SETTINGS='1'; Apply-MeSettings
    $kept=[IO.File]::ReadAllText($script:testIni)
    if ($kept -notmatch '(?im)^MotionBlur=false\r?$' -or $kept -notmatch '(?im)^TdMotionBlur=false\r?$' -or $kept -notmatch '(?im)^DepthOfField=false\r?$') { throw 'KEEP_SETTINGS must not enable VR blur' }
    if ($kept -notmatch '(?im)^ResX=1280\r?$' -or $kept -notmatch '(?im)^Fullscreen=False\r?$') { throw 'KEEP_SETTINGS changed unrelated settings' }
    Restore-MeSettings
    if ([IO.File]::ReadAllText($script:testIni) -cne $original) { throw 'KEEP_SETTINGS original was not restored' }
    Remove-Item Env:MEVR_KEEP_SETTINGS -ErrorAction SilentlyContinue
    # 07.12: игра сохранила свои настройки за сеанс — они остаются, навязанное VR возвращается; качество больше не навязывается
    $original="[SystemSettings]`r`nResX=2560`r`nResY=1440`r`nFullscreen=True`r`nMaxMultisamples=1`r`nMaxSmoothedFrameRate=62`r`nMotionBlur=True`r`nTdMotionBlur=True`r`nDepthOfField=True`r`n"
    [IO.File]::WriteAllText($script:testIni,$original,[Text.Encoding]::ASCII); Remove-Item -LiteralPath "$($script:testIni).mevr-vr-defaults" -ErrorAction SilentlyContinue
    Apply-MeSettings
    $run=[IO.File]::ReadAllText($script:testIni)
    if($run -notmatch '(?m)^MaxMultisamples=4?$' -or $run -notmatch '(?m)^MaxSmoothedFrameRate=72?$') { throw 'First run must apply VR quality and FPS cap' }
    [IO.File]::WriteAllText($script:testIni,($run -replace 'MaxMultisamples=4','MaxMultisamples=2' -replace 'ResX=2560','ResX=3200'),[Text.Encoding]::ASCII)   # игрок поменял MSAA и разрешение
    Restore-MeSettings
    $after=[IO.File]::ReadAllText($script:testIni)
    if($after -notmatch '(?m)^MaxMultisamples=2?$' -or $after -notmatch '(?m)^ResX=3200?$') { throw "Player changes were lost: $after" }
    if($after -notmatch '(?m)^MaxSmoothedFrameRate=62?$' -or $after -notmatch '(?m)^MotionBlur=True?$' -or $after -notmatch '(?m)^DepthOfField=True?$') { throw "VR-only values were not put back: $after" }
    if(-not (Test-Path -LiteralPath "$($script:testIni).mevr-vr-defaults")) { throw 'Quality mark missing after a saved session' }
    Apply-MeSettings
    if([IO.File]::ReadAllText($script:testIni) -notmatch '(?m)^MaxMultisamples=2?$') { throw 'Quality forced again over player choice' }
    Restore-MeSettings
    if([IO.File]::ReadAllText($script:testIni) -notmatch '(?m)^MaxMultisamples=2?$') { throw 'Unchanged-session restore lost player choice' }
    Write-Output 'PASS missing and duplicate motion-blur keys, scope and restore'
} finally {
    $env:MEVR_KEEP_SETTINGS=$priorKeep
    if(Test-Path -LiteralPath $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
}
