$ErrorActionPreference = 'Stop'
$scriptPath = Join-Path $PSScriptRoot '..\tools\headset_test.ps1'
$testDir = Join-Path $env:TEMP ('mevr-owner-test-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $testDir | Out-Null
$oldLocal = $env:LOCALAPPDATA
$oldUserProfile = $env:USERPROFILE
$env:LOCALAPPDATA = $testDir
$env:USERPROFILE = $testDir
$global:stopCalled = $false
$global:startCalled = $false
function global:Get-Process { [CmdletBinding()] param([string[]]$Name) [pscustomobject]@{ Id = 424242; ProcessName = 'MirrorsEdge' } }
function global:Stop-Process { [CmdletBinding()] param([Parameter(ValueFromPipeline=$true)]$InputObject, [switch]$Force) process { $global:stopCalled = $true; throw 'FOREIGN_PROCESS_WOULD_BE_STOPPED' } }
function global:Start-Process { [CmdletBinding()] param($FilePath, $ArgumentList, $WorkingDirectory, $WindowStyle, [switch]$PassThru) $global:startCalled = $true; throw 'PROCESS_SHOULD_NOT_START' }
try {
    $failure = $null
    try { & $scriptPath -Puppet } catch { $failure = $_.Exception.Message }
    if ($global:stopCalled) { throw 'foreign process was targeted for termination' }
    if ($global:startCalled) { throw 'new process started despite foreign process' }
    if (-not $failure -or $failure -notmatch 'already running') { throw "expected explicit ownership refusal, got: $failure" }
    if (Test-Path (Join-Path $testDir 'MeVR')) { throw 'preflight changed logs or settings' }
    Write-Output 'ownership preflight: PASS'

    $fakeGame = Join-Path $testDir 'Game'
    $fakeBin = Join-Path $fakeGame 'Binaries'
    New-Item -ItemType Directory -Force $fakeBin | Out-Null
    $target = Join-Path $fakeBin 'd3d9.dll'; $candidate = Join-Path $testDir 'candidate.dll'
    [IO.File]::WriteAllText($target, 'original'); [IO.File]::WriteAllText($candidate, 'candidate')
    function global:Get-Process { [CmdletBinding()] param([string[]]$Name) if ($Name -contains 'mevr_host') { [pscustomobject]@{ Id = 424242; ProcessName = 'mevr_host' } } }
    $failure = $null
    try { & (Join-Path $PSScriptRoot '..\install.ps1') -Game $fakeGame -Dll $candidate } catch { $failure = $_.Exception.Message }
    if ($failure -notmatch 'Игра или VR-хост уже запущены' -or [IO.File]::ReadAllText($target) -ne 'original') { throw "installer did not refuse foreign host explicitly: $failure" }
    Write-Output 'installer host ownership: PASS'

    function global:Get-Process { [CmdletBinding()] param([string[]]$Name) if ($Name -contains 'MirrorsEdge') { [pscustomobject]@{ Id = 424244; ProcessName = 'MirrorsEdge' } } }
    $failure = $null
    try { & (Join-Path $PSScriptRoot '..\install.ps1') -Game $fakeGame -Dll $candidate } catch { $failure = $_.Exception.Message }
    if ($failure -notmatch 'Игра или VR-хост уже запущены' -or [IO.File]::ReadAllText($target) -ne 'original') { throw "installer did not refuse foreign game explicitly: $failure" }
    Write-Output 'installer game ownership: PASS'

    $global:stopCalled = $false
    $global:startCount = 0
    $global:hostKilled = $false
    $global:ownedHost = [pscustomobject]@{ Id = 12345; HasExited = $false }
    $global:ownedHost | Add-Member ScriptMethod Kill { $global:hostKilled = $true; $this.HasExited = $true }
    $global:ownedHost | Add-Member ScriptMethod WaitForExit { param([int]$timeout) $global:hostWaitMs = $timeout; return $true }
    function global:Get-Process { [CmdletBinding()] param([string[]]$Name) }
    function global:Start-Sleep { [CmdletBinding()] param([int]$Seconds) }
    function global:Start-Process {
        [CmdletBinding()] param($FilePath, $ArgumentList, $WorkingDirectory, $WindowStyle, [switch]$PassThru)
        $global:startCount++
        if ($global:startCount -eq 1) { return $global:ownedHost }
        throw 'SYNTHETIC_GAME_START_FAILURE'
    }
    $failure = $null
    try { & $scriptPath -Puppet } catch { $failure = $_.Exception.Message }
    if ($failure -notmatch 'SYNTHETIC_GAME_START_FAILURE') { throw "unexpected failure: $failure" }
    if (-not $global:hostKilled -or $global:hostWaitMs -ne 5000) { throw 'owned host cleanup was not bounded after game start failure' }
    if ($global:stopCalled) { throw 'cleanup targeted processes by name' }
    Write-Output 'owned cleanup after failure: PASS'

    $global:startCount = 0; $global:hostKilled = $false; $global:queryCount = 0
    $global:ownedHost.HasExited = $false
    function global:Get-Process {
        [CmdletBinding()] param([string[]]$Name)
        $global:queryCount++
        if ($global:queryCount -eq 2) { [pscustomobject]@{ Id = 424242; ProcessName = 'MirrorsEdge' } }
    }
    $failure = $null
    try { & $scriptPath -Puppet } catch { $failure = $_.Exception.Message }
    if ($failure -notmatch 'already running' -or $global:startCount -ne 1 -or -not $global:hostKilled -or $global:stopCalled) {
        throw "mid-start ownership conflict not handled: $failure"
    }
    Write-Output 'mid-start ownership conflict: PASS'

    $global:startCount = 0; $global:hostKilled = $false; $global:queryCount = 0
    $global:ownedHost.HasExited = $false
    function global:Get-Process {
        [CmdletBinding()] param([string[]]$Name)
        $global:queryCount++
        if ($global:queryCount -eq 2) { [pscustomobject]@{ Id = 424243; ProcessName = 'mevr_host' } }
    }
    $failure = $null
    try { & $scriptPath -Puppet } catch { $failure = $_.Exception.Message }
    if ($failure -notmatch 'already running' -or $global:startCount -ne 1 -or -not $global:hostKilled -or $global:stopCalled) {
        throw "mid-start host conflict not handled: $failure"
    }
    Write-Output 'mid-start host conflict: PASS'

    $global:startCount = 0; $global:hostKilled = $false; $global:gameKilled = $false
    $global:ownedHost.HasExited = $false
    $global:ownedGame = [pscustomobject]@{ Id = 12346; HasExited = $false }
    $global:ownedGame | Add-Member ScriptMethod Kill { $global:gameKilled = $true; $this.HasExited = $true }
    $global:ownedGame | Add-Member ScriptMethod WaitForExit { param([int]$timeout) $global:gameWaitMs = $timeout; return $true }
    function global:Get-Process { [CmdletBinding()] param([string[]]$Name) }
    function global:Start-Process {
        [CmdletBinding()] param($FilePath, $ArgumentList, $WorkingDirectory, $WindowStyle, [switch]$PassThru)
        $global:startCount++
        if ($global:startCount -eq 1) { return $global:ownedHost }
        return $global:ownedGame
    }
    & $scriptPath -Puppet -Seconds 1
    if (-not $global:hostKilled -or -not $global:gameKilled -or $global:stopCalled -or $global:hostWaitMs -ne 5000 -or $global:gameWaitMs -ne 5000) {
        throw 'timed cleanup did not target precisely the owned processes'
    }
    Write-Output 'timed owned cleanup: PASS'

    $global:startCount = 0; $global:hostKilled = $false; $global:gameKilled = $false
    $global:ownedHost.HasExited = $false; $global:ownedGame.HasExited = $false
    $global:ownedGame | Add-Member -Force ScriptMethod Kill { $global:gameKilled = $true }
    $failure = $null
    try { & $scriptPath -Puppet -Seconds 1 3>$null } catch { $failure = $_.Exception.Message }
    if ($failure -notmatch 'Не удалось завершить') { throw "expected cleanup failure for a stuck owned game, got: $failure" }
    Write-Output 'stuck owned process reported: PASS'
} finally {
    Remove-Item Function:\global:Get-Process,Function:\global:Stop-Process,Function:\global:Start-Process,Function:\global:Start-Sleep -ErrorAction SilentlyContinue
    $env:LOCALAPPDATA = $oldLocal
    $env:USERPROFILE = $oldUserProfile
    Remove-Item -LiteralPath $testDir -Recurse -Force -ErrorAction SilentlyContinue
}
