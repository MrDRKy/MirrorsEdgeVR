$ErrorActionPreference='Stop'
$source=Join-Path $PSScriptRoot '..\tools\headset_test.ps1'
$tokens=$null; $errors=$null
$ast=[Management.Automation.Language.Parser]::ParseFile($source,[ref]$tokens,[ref]$errors)
foreach($name in @('Get-MeRenderMode','Apply-MeSettings','Restore-MeSettings')) {
    $fn=$ast.Find({param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $name},$true)
    if(-not $fn) { throw "Missing function $name" }
    $body=$fn.Extent.Text
    if($name -eq 'Apply-MeSettings') { $body=[regex]::Replace($body,'(?m)^    \$ini = Join-Path .*$', '    $ini = $script:testIni',1) }
    Invoke-Expression $body
}
$tmp=Join-Path $env:TEMP ('mevr-resolution-'+[guid]::NewGuid().ToString('N'))
try {
    New-Item -ItemType Directory -Force $tmp | Out-Null
    $data=$tmp; $Game=Join-Path $tmp 'game'; New-Item -ItemType Directory -Force "$Game\Binaries" | Out-Null
    $script:testIni=Join-Path $tmp 'TdEngine.ini'; $env:MEVR_KEEP_SETTINGS=$null
    $ini="[SystemSettings]`r`nResX=1920`r`nResY=1080`r`nFullscreen=True`r`nMotionBlur=True`r`nTdMotionBlur=True`r`n"
    [IO.File]::WriteAllText($script:testIni,$ini)
    [IO.File]::WriteAllText("$Game\Binaries\d3d9.dll",'old')
    if (Get-MeRenderMode -Ini $script:testIni) { throw 'Default must not enable an override' }
    [IO.File]::WriteAllText((Join-Path $data 'render_resolution.txt'),'4800x2700')
    $failed=$false; try { $null=Get-MeRenderMode -Ini $script:testIni } catch { $failed=$true }; if (-not $failed) { throw 'Old DLL must reject override' }
    [IO.File]::WriteAllText("$Game\Binaries\d3d9.dll",'MEVR_RENDER_MODE')
    if ((Get-MeRenderMode -Ini $script:testIni) -ne '4800x2700') { throw 'Valid mode not read' }
    $env:MEVR_RENDER_MODE=Get-MeRenderMode -Ini $script:testIni
    Apply-MeSettings
    $actual=[IO.File]::ReadAllText($script:testIni)
    if ($actual -notmatch '(?m)^ResX=4800\r?$' -or $actual -notmatch '(?m)^ResY=2700\r?$') { throw 'Selected mode not written to ini' }
    Restore-MeSettings
    if ([IO.File]::ReadAllText($script:testIni) -cne $ini) { throw 'Original ini not restored' }
    [IO.File]::WriteAllText((Join-Path $data 'render_resolution.txt'),'999999x1')
    $failed=$false; try { $null=Get-MeRenderMode -Ini $script:testIni } catch { $failed=$true }; if (-not $failed) { throw 'Invalid mode must reject' }
    [IO.File]::WriteAllText((Join-Path $data 'render_resolution.txt'),'4800x2700')
    Remove-Item $script:testIni
    $failed=$false; try { $null=Get-MeRenderMode -Ini $script:testIni } catch { $failed=$true }; if (-not $failed) { throw 'Missing ini must reject' }
    Write-Host 'PASS resolution mode selection, compatibility and ini restore'
} finally { Remove-Item Env:MEVR_RENDER_MODE -ErrorAction SilentlyContinue; if(Test-Path $tmp) {Remove-Item -LiteralPath $tmp -Recurse -Force} }
