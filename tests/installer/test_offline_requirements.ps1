$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $root 'tools\Install-Requirements.ps1')
$script:vc=$false; $script:bus=$false; $script:calls=@()
function Test-VcRuntime { return $script:vc }
function Test-ViGEmBus { return $script:bus }
function Start-MevrDependency([string]$Path,[string]$Arguments) {
  $script:calls+=@([IO.Path]::GetFileName($Path))
  if ($Path -like '*vc_redist*') { $script:vc=$true } else { $script:bus=$true }
}
$missing=@(Install-MevrRequirements (Join-Path $root 'redist'))
if ($missing.Count -or $script:calls.Count -ne 2) { throw 'Both missing dependencies must be installed locally' }
$script:calls=@(); $missing=@(Install-MevrRequirements (Join-Path $root 'redist'))
if ($missing.Count -or $script:calls.Count) { throw 'Installed dependencies must be skipped' }
function Start-MevrDependency([string]$Path,[string]$Arguments) { throw 'UAC cancelled' }
$script:bus=$false; $missing=@(Install-MevrRequirements (Join-Path $root 'redist'))
if ($missing.Count -ne 1 -or $missing[0] -notmatch 'ViGEm') { throw 'Failure must be reported' }
Write-Host 'PASS local requirements, already installed, cancelled'
