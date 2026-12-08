$ErrorActionPreference='Stop'
$tmp=Join-Path $env:TEMP ('mevr-resolution-launch-'+[guid]::NewGuid().ToString('N'))
$old=@{LOCALAPPDATA=$env:LOCALAPPDATA; MEVR_RENDER_MODE=$env:MEVR_RENDER_MODE; MEVR_KEEP_SETTINGS=$env:MEVR_KEEP_SETTINGS}
New-Item -ItemType Directory -Force "$tmp\MeVR","$tmp\game\Binaries" | Out-Null
$env:LOCALAPPDATA=$tmp; Remove-Item Env:MEVR_KEEP_SETTINGS,Env:MEVR_RENDER_MODE -ErrorAction SilentlyContinue
$ini="$tmp\TdEngine.ini"; $global:resolutionFixtureIni=$ini
$original="[SystemSettings]`r`nResX=1920`r`nResY=1080`r`nFullscreen=True`r`nMotionBlur=True`r`nTdMotionBlur=True`r`n"
[IO.File]::WriteAllText($ini,$original)
[IO.File]::WriteAllText("$tmp\MeVR\render_resolution.txt",'4800x2700')
[IO.File]::WriteAllText("$tmp\game\Binaries\d3d9.dll",'MEVR_RENDER_MODE')
[IO.File]::WriteAllText("$tmp\host.exe",'fixture')
$source=Get-Content -Raw (Join-Path $PSScriptRoot '..\tools\headset_test.ps1')
$source=$source.Replace("(Join-Path ([Environment]::GetFolderPath('MyDocuments')) `"EA Games\Mirror's Edge\TdGame\Config\TdEngine.ini`")",'$global:resolutionFixtureIni')
$source=[regex]::Replace($source,'(?m)^    \$ini = Join-Path .*$', '    $ini = $global:resolutionFixtureIni',1)
$copy=Join-Path $tmp 'headset_test.ps1'; [IO.File]::WriteAllText($copy,$source,[Text.UTF8Encoding]::new($true))
$global:resolutionStarts=0; $global:resolutionWitness=$null
function global:Get-Process { [CmdletBinding()] param([string[]]$Name) }
function global:Start-Sleep { [CmdletBinding()] param([int]$Seconds) }
function global:Start-Process {
    [CmdletBinding()] param($FilePath,$ArgumentList,$WorkingDirectory,$WindowStyle,[switch]$PassThru)
    $global:resolutionStarts++
    if ($global:resolutionStarts -eq 2) { $global:resolutionWitness=@($env:MEVR_RENDER_MODE,[IO.File]::ReadAllText($global:resolutionFixtureIni)) }
    $p=[pscustomobject]@{Id=100+$global:resolutionStarts; HasExited=$false}
    $p | Add-Member ScriptMethod Kill { $this.HasExited=$true }
    $p | Add-Member ScriptMethod WaitForExit { param([int]$timeout) return $true }
    return $p
}
try {
    & $copy -Puppet -Seconds 1 -HostExe "$tmp\host.exe" -Game "$tmp\game" | Out-Null
    if ($global:resolutionStarts -ne 2 -or $global:resolutionWitness[0] -ne '4800x2700' -or $global:resolutionWitness[1] -notmatch '(?m)^ResX=4800\r?$' -or $global:resolutionWitness[1] -notmatch '(?m)^ResY=2700\r?$') { throw 'Selected mode did not reach game process with matching settings' }
    if ([IO.File]::ReadAllText($ini) -cne $original) { throw 'Original game settings not restored' }
    Write-Output 'PASS selected mode reaches game process; settings restored'
} finally {
    Remove-Item Function:\global:Get-Process,Function:\global:Start-Process,Function:\global:Start-Sleep -ErrorAction SilentlyContinue
    foreach($key in $old.Keys) { [Environment]::SetEnvironmentVariable($key,$old[$key],'Process') }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
