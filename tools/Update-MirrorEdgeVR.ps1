param(
    [switch]$Check,
    [switch]$Apply,
    [switch]$Recover,
    [switch]$NeedsRecovery,
    [switch]$RestartLauncher,
    [string]$Repository = 'MrDRKy/MirrorsEdgeVR',
    [string]$FeedOverride = '',
    [string]$Root = '',
    [int]$WaitPid = 0,
    [string]$TestConfigDir = '',
    [string]$TestDesktopDirectory = '',
    [string]$TestResult = '',
    [string]$TestFault = ''
)
$ErrorActionPreference = 'Stop'
if (-not $Root) { $Root = Split-Path $PSScriptRoot -Parent }
$root = [IO.Path]::GetFullPath($Root)
$log = Join-Path $env:LOCALAPPDATA 'MeVR\updater.log'
function Log([string]$Message) {
    try { [IO.Directory]::CreateDirectory((Split-Path $log)) | Out-Null; [IO.File]::AppendAllText($log, "$(Get-Date -Format o) $Message`r`n") } catch {}
}
# 08.12: window shown while the launcher is closed for an update (the user saw everything vanish and thought it broke).
# Separate hidden PowerShell process: closes itself when this updater exits; stage text comes from update_status.txt.
$updateStatus = Join-Path $env:LOCALAPPDATA 'MeVR\update_status.txt'
function Set-MevrUpdateStatus([string]$Text) {
    try { [IO.Directory]::CreateDirectory((Split-Path $updateStatus)) | Out-Null; [IO.File]::WriteAllText($updateStatus, $Text) } catch {}
}
function Start-MevrUpdateSplash {
    $code = @'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$pp = __PID__; $sf = '__STATUS__'
$f = New-Object Windows.Forms.Form
$f.Text = "Mirror's Edge VR"; $f.FormBorderStyle = 'FixedDialog'; $f.ControlBox = $false; $f.StartPosition = 'CenterScreen'
$f.ClientSize = New-Object Drawing.Size(440, 136); $f.TopMost = $true; $f.BackColor = [Drawing.Color]::White; $f.ShowInTaskbar = $true
$t = New-Object Windows.Forms.Label; $t.Text = "Updating Mirror's Edge VR..."; $t.Font = New-Object Drawing.Font('Segoe UI', 13, [Drawing.FontStyle]::Bold); $t.SetBounds(20, 12, 400, 30)
$s = New-Object Windows.Forms.Label; $s.Text = 'Preparing...'; $s.Font = New-Object Drawing.Font('Segoe UI', 10); $s.SetBounds(20, 46, 400, 22)
$b = New-Object Windows.Forms.ProgressBar; $b.Style = 'Marquee'; $b.MarqueeAnimationSpeed = 30; $b.SetBounds(20, 76, 400, 18)
$n = New-Object Windows.Forms.Label; $n.Text = 'Please wait. The launcher will reopen automatically.'; $n.Font = New-Object Drawing.Font('Segoe UI', 9); $n.ForeColor = [Drawing.Color]::DimGray; $n.SetBounds(20, 104, 400, 20)
$f.Controls.AddRange(@($t, $s, $b, $n))
$tm = New-Object Windows.Forms.Timer; $tm.Interval = 300
$tm.Add_Tick({ if (-not (Get-Process -Id $pp -ErrorAction SilentlyContinue)) { $tm.Stop(); $f.Close(); return }; try { $x = [IO.File]::ReadAllText($sf).Trim(); if ($x) { $s.Text = $x } } catch {} })
$tm.Start(); [void]$f.ShowDialog()
'@
    $code = $code.Replace('__PID__', [string]$PID).Replace('__STATUS__', $updateStatus.Replace("'", "''"))
    $enc = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($code))
    # CreateNoWindow, not -WindowStyle Hidden: SW_HIDE from STARTUPINFO would hide the form itself (first window of the process).
    try {
        $psi = New-Object Diagnostics.ProcessStartInfo((Join-Path $env:WINDIR 'System32\WindowsPowerShell\v1.0\powershell.exe'), "-NoProfile -STA -ExecutionPolicy Bypass -EncodedCommand $enc")
        $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true
        [void][Diagnostics.Process]::Start($psi)
    } catch { Log "Update window failed: $($_.Exception.Message)" }
}
function Parse-Version([string]$Text) {
    if ($Text -notmatch '^v?(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?$') { return $null }
    return @{ Major=[bigint]$Matches[1]; Minor=[bigint]$Matches[2]; Patch=[bigint]$Matches[3]; Pre=$Matches[4]; Text=$Text.TrimStart('v') }
}
function Compare-Version($A, $B) {
    foreach ($part in 'Major','Minor','Patch') { if ($A[$part] -gt $B[$part]) { return 1 }; if ($A[$part] -lt $B[$part]) { return -1 } }
    if (-not $A.Pre -and -not $B.Pre) { return 0 }; if (-not $A.Pre) { return 1 }; if (-not $B.Pre) { return -1 }
    $aParts = $A.Pre.Split('.'); $bParts = $B.Pre.Split('.')
    for ($i=0; $i -lt [Math]::Max($aParts.Length,$bParts.Length); $i++) {
        if ($i -ge $aParts.Length) { return -1 }; if ($i -ge $bParts.Length) { return 1 }
        $an=$aParts[$i] -match '^\d+$'; $bn=$bParts[$i] -match '^\d+$'
        if ($an -and $bn) { $c=[bigint]::Parse($aParts[$i]).CompareTo([bigint]::Parse($bParts[$i])) }
        elseif ($an -ne $bn) { $c=if ($an) {-1} else {1} }
        else { $c=[string]::CompareOrdinal($aParts[$i],$bParts[$i]) }
        if ($c -ne 0) { return [Math]::Sign($c) }
    }
    return 0
}
function Get-MevrReleases($Repository,$Current) {
    $headers=@{'User-Agent'='MirrorsEdgeVR-Updater'}
    try { $tags=@(Invoke-RestMethod -Uri "https://api.github.com/repos/$Repository/tags?per_page=100" -Headers $headers -TimeoutSec 2 | ForEach-Object { $_ }) }
    catch {
        Log "Tag discovery failed: $($_.Exception.Message)"
        return @(Invoke-RestMethod -Uri "https://api.github.com/repos/$Repository/releases?per_page=100" -Headers $headers -TimeoutSec 2 | ForEach-Object { $_ })
    }
    $pending=New-Object 'System.Collections.Generic.List[object]'
    foreach ($t in $tags) { $name=[string]$t.name; $v=Parse-Version $name; if ($v -and (Compare-Version $v $Current) -gt 0) { $pending.Add(@{name=$name;version=$v}) } }
    for ($i=0; $i -lt 3 -and $pending.Count -gt 0; $i++) {
        $highest=0
        for ($j=1; $j -lt $pending.Count; $j++) { if ((Compare-Version $pending[$j].version $pending[$highest].version) -gt 0) { $highest=$j } }
        $item=$pending[$highest]; $pending.RemoveAt($highest)
        try {
            $name=[Uri]::EscapeDataString([string]$item.name)
            $release=Invoke-RestMethod -Uri "https://api.github.com/repos/$Repository/releases/tags/$name" -Headers $headers -TimeoutSec 2 -ErrorAction Stop
            if ($release -and -not $release.draft -and $release.tag_name -ceq $item.name) { return @($release) }
        } catch { Log "Tag release lookup failed for $($item.name): $($_.Exception.Message)" }
    }
    return @()
}
$versionPath = Join-Path $root 'VERSION'
$result = [ordered]@{ currentVersion=''; latestVersion=''; updateAvailable=$false }
try {
    if ($Apply -and $RestartLauncher) { Set-MevrUpdateStatus 'Preparing...'; Start-MevrUpdateSplash }
    if ($Apply -or $Recover -or $NeedsRecovery) {
        . (Join-Path $PSScriptRoot 'UpdateApply.ps1')
        $mutexKey=Split-Path (Get-MevrJournalDirectory $root) -Leaf
        $updateMutex=New-Object Threading.Mutex($false, "Local\MirrorEdgeVRUpdate-$mutexKey")
        try { $updateLocked=$updateMutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $updateLocked=$true }
        if (-not $updateLocked) { throw 'Another update is already in progress.' }
        if ($WaitPid -gt 0) { $p=Get-Process -Id $WaitPid -ErrorAction SilentlyContinue; if ($p -and -not $p.WaitForExit(15000)) { throw 'Launcher did not exit.' } }
        if ($NeedsRecovery) { @{ needsRecovery=[bool](Get-MevrRecoveryContext $root) } | ConvertTo-Json -Compress; exit 0 }
        if ($Recover) {
            $null=Restore-MevrPendingUpdate $root
            if ($TestResult) { $testRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')+'\'; if (-not $root.StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase) -or -not [IO.Path]::GetFullPath($TestResult).StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase)) { throw 'Recovery test is not isolated.' }; [IO.File]::WriteAllText($TestResult,'ok') }
            if ($RestartLauncher) { $updateMutex.ReleaseMutex(); $updateLocked=$false; Start-Process -FilePath (Join-Path $root 'MirrorsEdgeVR.exe') }; exit 0
        }
        if (Get-MevrRecoveryContext $root) { $null=Restore-MevrPendingUpdate $root }
    }
    if (-not (Test-Path -LiteralPath $versionPath -PathType Leaf)) { throw 'No VERSION; update check skipped.' }
    if (-not $FeedOverride -and (Test-Path -LiteralPath (Join-Path $root 'launcher-app') -PathType Container)) { throw 'Development source tree; update check skipped.' }
    $current = Parse-Version ([IO.File]::ReadAllText($versionPath).Trim())
    if (-not $current) { throw 'Invalid installed version.' }
    $result.currentVersion=$current.Text; $result.latestVersion=$current.Text
    if ($FeedOverride) { $releases = @((Get-Content -LiteralPath $FeedOverride -Raw | ConvertFrom-Json) | ForEach-Object { $_ }) }
    else {
        if ($Repository -notmatch '^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$') { throw 'Invalid repository.' }
        $releases = @(Get-MevrReleases $Repository $current)
    }
    $best=$current; $bestRelease=$null
    foreach ($release in $releases) {
        if ($release.draft) { continue }
        $candidate=Parse-Version ([string]$release.tag_name)
        if ($candidate -and (Compare-Version $candidate $best) -gt 0) { $best=$candidate; $bestRelease=$release }
    }
    $result.latestVersion=$best.Text; $result.updateAvailable=(Compare-Version $best $current) -gt 0
    if ($Apply -and $result.updateAvailable) { Install-MevrUpdate $root $bestRelease $best.Text ([bool]$FeedOverride) $TestConfigDir $TestDesktopDirectory $TestFault }
    if ($Apply -and $TestResult) {
        $testRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')+'\'
        if (-not $FeedOverride -or -not [IO.Path]::GetFullPath($root).StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase) -or -not [IO.Path]::GetFullPath($TestResult).StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase)) { throw 'Test result path is not isolated.' }
        [IO.File]::WriteAllText($TestResult,'ok')
    }
    if ($Apply -and $RestartLauncher) { Set-MevrUpdateStatus 'Done. Starting the launcher...'; $updateMutex.ReleaseMutex(); $updateLocked=$false; Start-Process -FilePath (Join-Path $root 'MirrorsEdgeVR.exe') }
} catch {
    Log $_.Exception.Message
    if ($Apply -or $Recover -or $NeedsRecovery) {
        [Console]::Error.WriteLine($_.Exception.Message)
        if ($TestResult) { try { $testRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')+'\'; if ($root.StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase) -and [IO.Path]::GetFullPath($TestResult).StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase)) { [IO.File]::WriteAllText($TestResult,'error: '+$_.Exception.Message) } } catch {} }
        if ($RestartLauncher) {
            try { Add-Type -AssemblyName System.Windows.Forms; [Windows.Forms.MessageBox]::Show("Update failed: $($_.Exception.Message)","Mirror's Edge VR") | Out-Null } catch {}
            if ($updateLocked) { $updateMutex.ReleaseMutex(); $updateLocked=$false }
            $canRestart=$false
            if ($Apply) { try { $canRestart= -not [bool](Get-MevrRecoveryContext $root) } catch {} }
            if ($canRestart) { try { Start-Process -FilePath (Join-Path $root 'MirrorsEdgeVR.exe') } catch {} }
        }
        exit 1
    }
}
finally { if ($updateLocked) { $updateMutex.ReleaseMutex() }; if ($updateMutex) { $updateMutex.Dispose() } }
$result | ConvertTo-Json -Compress
