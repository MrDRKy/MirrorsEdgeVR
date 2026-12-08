$ErrorActionPreference='Stop'
$tmp=Join-Path $env:TEMP ('mevr-hmd-guard-'+[guid]::NewGuid().ToString('N'))
try {
    New-Item -ItemType Directory -Force "$tmp\game\Binaries","$tmp\local\MeVR" | Out-Null
    $ini=Join-Path $tmp 'TdEngine.ini'; $selection="$tmp\local\MeVR\render_resolution.txt"; $dll="$tmp\game\Binaries\d3d9.dll"
    [IO.File]::WriteAllText($ini,'ini original'); [IO.File]::WriteAllText($dll,'dll original'); [IO.File]::WriteAllText($selection,'default'); [IO.File]::WriteAllText("$ini.mevr-user-settings",'backup original')
    $stub=Join-Path $tmp 'stub.ps1'
    @'
param([switch]$Puppet,[switch]$WideFov,[string]$HostExe,[string]$Game,[int]$Seconds)
if ((Get-FileHash (Join-Path $Game 'Binaries\d3d9.dll')).Hash -ne '56B9BDDFAD2D237A70EA16A3D9C8E2AA59967220A97520D799C6AA39A8891209') { throw 'Wrong candidate' }
if ([IO.File]::ReadAllText($env:MEVR_GUARD_SELECTION) -ne '4800x2700') { throw 'Wrong selection' }
[IO.File]::WriteAllText($env:MEVR_GUARD_INI,'changed ini')
[IO.File]::WriteAllText($env:MEVR_GUARD_INI+'.mevr-user-settings','changed backup')
if($env:MEVR_GUARD_FAIL) { throw 'Injected launch failure' }
'@ | Set-Content -Encoding UTF8 $stub
    $source=Get-Content -Raw (Join-Path $PSScriptRoot '..\..\..\artifacts\run-resolution-product-hmd-20261204.ps1')
    $source=[regex]::Replace($source,'(?m)^\$game=.*$',('$game='''+$tmp.Replace("'","''")+'\game'''),1)
    $source=[regex]::Replace($source,'(?m)^\$ini=.*$',('$ini='''+$ini.Replace("'","''")+''''),1)
    $source=[regex]::Replace($source,'(?m)^\$selection=.*$',('$selection='''+$selection.Replace("'","''")+''''),1)
    $source=$source.Replace("(Join-Path `$root 'mods\me-vr\tools\headset_test.ps1')",("'"+$stub.Replace("'","''")+"'"))
    $copy=Join-Path $tmp 'guard.ps1'; [IO.File]::WriteAllText($copy,$source,[Text.UTF8Encoding]::new($true))
    $env:MEVR_GUARD_INI=$ini; $env:MEVR_GUARD_SELECTION=$selection
    & $copy -Seconds 30
    if([IO.File]::ReadAllText($ini) -ne 'ini original' -or [IO.File]::ReadAllText($dll) -ne 'dll original' -or [IO.File]::ReadAllText($selection) -ne 'default' -or [IO.File]::ReadAllText("$ini.mevr-user-settings") -ne 'backup original') { throw 'Guard failed to restore originals' }
    $env:MEVR_GUARD_FAIL='1'; $failed=$false
    try { & $copy -Seconds 30 } catch { $failed=$true }
    if(-not $failed -or [IO.File]::ReadAllText($ini) -ne 'ini original' -or [IO.File]::ReadAllText($dll) -ne 'dll original' -or [IO.File]::ReadAllText($selection) -ne 'default' -or [IO.File]::ReadAllText("$ini.mevr-user-settings") -ne 'backup original') { throw 'Guard failed to restore after launch failure' }
    Write-Host 'PASS isolated HMD guard: candidate selection and byte restoration'
} finally {
    Remove-Item Env:MEVR_GUARD_INI,Env:MEVR_GUARD_SELECTION,Env:MEVR_GUARD_FAIL -ErrorAction SilentlyContinue
    if(Test-Path $tmp) {Remove-Item -LiteralPath $tmp -Recurse -Force}
}
