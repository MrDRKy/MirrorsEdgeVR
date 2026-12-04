$ErrorActionPreference='Stop'
$scriptPath=Join-Path $PSScriptRoot '..\tools\headset_test.ps1'
$tmp=Join-Path $env:TEMP ('mevr-hands-launch-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force "$tmp\MeVR","$tmp\game\Binaries" | Out-Null
[IO.File]::WriteAllText("$tmp\MeVR\menu_host.txt","host.hands = 1`n")
[IO.File]::WriteAllText("$tmp\host.exe",'fixture')
$env:LOCALAPPDATA=$tmp; $env:MEVR_KEEP_SETTINGS='1'
$global:starts=0; $global:hostValue=$null
function global:Get-Process { [CmdletBinding()] param([string[]]$Name) }
function global:Start-Sleep { [CmdletBinding()] param([int]$Seconds) }
function global:Start-Process {
    [CmdletBinding()] param($FilePath,$ArgumentList,$WorkingDirectory,$WindowStyle,[switch]$PassThru)
    $global:starts++
    if ($global:starts -eq 1) { $global:hostValue=$env:MEVR_NOHANDS }
    $p=[pscustomobject]@{Id=100+$global:starts; HasExited=$false}
    $p | Add-Member ScriptMethod Kill { $this.HasExited=$true }
    $p | Add-Member ScriptMethod WaitForExit { param([int]$timeout) return $true }
    return $p
}
try {
    Remove-Item Env:MEVR_NOHANDS,Env:MEVR_ALLOW_TEST_HANDS -ErrorAction SilentlyContinue
    & $scriptPath -Puppet -Seconds 1 -HostExe "$tmp\host.exe" -Game "$tmp\game" | Out-Null
    if ($global:hostValue -ne '1') { throw 'Saved test hands were not blocked at XR host launch' }
    if ([IO.File]::ReadAllText("$tmp\MeVR\menu_host.txt") -ne "host.hands = 1`n") { throw 'Saved profile was modified' }
    Remove-Item Env:MEVR_NOHANDS -ErrorAction SilentlyContinue
    $env:MEVR_ALLOW_TEST_HANDS='1'; $global:starts=0; $global:hostValue='unset'
    & $scriptPath -Puppet -Seconds 1 -HostExe "$tmp\host.exe" -Game "$tmp\game" | Out-Null
    if ($global:hostValue) { throw 'Explicit developer test-hands opt-in was blocked' }
    Remove-Item Env:MEVR_NOHANDS,Env:MEVR_ALLOW_TEST_HANDS -ErrorAction SilentlyContinue
    $global:starts=0; $global:hostValue='unset'
    & $scriptPath -Skate -Seconds 1 -HostExe "$tmp\host.exe" -Game "$tmp\game" | Out-Null
    if ($global:hostValue) { throw 'Skate board rendering was disabled' }
    Write-Output 'PASS host test-hands launch gate and explicit diagnostic opt-in'
} finally {
    Remove-Item Function:\global:Get-Process,Function:\global:Start-Process,Function:\global:Start-Sleep -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
