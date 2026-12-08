. (Join-Path $PSScriptRoot 'UpdateTransaction.ps1')
Add-Type -AssemblyName System.IO.Compression
. (Join-Path $PSScriptRoot 'UpdateChild.ps1')
Add-Type -AssemblyName System.IO.Compression.FileSystem
. (Join-Path $PSScriptRoot 'UpdateZipSafety.ps1')

function Remove-MevrDownload([string]$Path) {
    if (-not $Path) { return }
    try {
        $full=[IO.Path]::GetFullPath($Path).TrimEnd('\','/')
        $temp=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\','/')
        if ((Split-Path $full -Parent) -ine $temp -or (Split-Path $full -Leaf) -notmatch '^mevr-update-download-[0-9a-f]{32}$') { throw 'Unsafe temporary download path.' }
        if (Test-Path -LiteralPath $full) { $item=Get-Item -LiteralPath $full -Force; if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Temporary download is a link.' }; Remove-Item -LiteralPath $full -Recurse -Force }
    } catch { Write-Warning "Could not remove update download: $($_.Exception.Message)" }
}
function Get-MevrJournalDirectory([string]$Root) {
    $sha=[Security.Cryptography.SHA256]::Create()
    try { $key=[BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes([IO.Path]::GetFullPath($Root).TrimEnd('\','/').ToLowerInvariant()))).Replace('-','').Substring(0,24) } finally { $sha.Dispose() }
    Join-Path $env:LOCALAPPDATA "MeVR\tx\$key"
}
function Get-MevrRecoveryContext([string]$Root) {
    $journal=Get-MevrJournalDirectory $Root
    $contextPath=Join-Path $journal 'context.json'; $manifest=Join-Path $journal 'journal.json'
    if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { return $null }
    $state=Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
    if ($state.restored) { return $null }
    if (-not (Test-Path -LiteralPath $contextPath -PathType Leaf)) { throw 'Update recovery context is missing.' }
    $context=Get-Content -LiteralPath $contextPath -Raw | ConvertFrom-Json
    if ([IO.Path]::GetFullPath([string]$context.root).TrimEnd('\','/') -ine [IO.Path]::GetFullPath($Root).TrimEnd('\','/')) { throw 'Update recovery root mismatch.' }
    return $context
}
function Restore-MevrPendingUpdate([string]$Root,[switch]$GameLockHeld) {
    $context=Get-MevrRecoveryContext $Root
    if (-not $context) { return $false }
    if (@(Get-Process -Name MirrorsEdge,mevr_host,MirrorsEdgeVR -ErrorAction SilentlyContinue).Count) { throw 'Close the launcher, game and VR host before update recovery.' }
    $gameLock=$null
    if (-not $GameLockHeld) { $gameLock=[IO.File]::Open((Join-Path ([string]$context.game) 'Binaries\MirrorsEdge.exe'),[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::None) }
    try {
    $dll=Join-Path ([string]$context.game) 'Binaries\d3d9.dll'
    if (Test-Path -LiteralPath $dll -PathType Leaf) {
        $actual=(Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash
        if ($actual -ine [string]$context.oldDll -and $actual -ine [string]$context.newDll) { throw 'The game DLL changed outside this update; automatic recovery stopped to preserve it.' }
    }
    $allowed=@($Root,[string]$context.game,[string]$context.config,[string]$context.desktop,(Join-Path $env:LOCALAPPDATA 'MeVR'))
    $manifest=Get-Content -LiteralPath (Join-Path (Get-MevrJournalDirectory $Root) 'journal.json') -Raw | ConvertFrom-Json
    $tutorial=Join-Path ([string]$context.game) 'TdGame\Localization\INT\TdGameUI.int'
    foreach ($item in @(@{path=$tutorial;old=[string]$context.oldTutorial;new=[string]$context.newTutorial},@{path="$tutorial.mevr-backup";old=[string]$context.oldTutorialBackup;new=[string]$context.newTutorialBackup})) {
        $current=if (Test-Path -LiteralPath $item.path -PathType Leaf) { (Get-FileHash -LiteralPath $item.path).Hash } else { '' }
        if ($current -ine $item.old -and $current -ine $item.new) { throw 'Tutorial text or its backup changed outside the update; recovery paused to preserve it.' }
    }
    Restore-MevrTransaction -JournalDirectory (Get-MevrJournalDirectory $Root) -AllowedRoots $allowed
    Remove-MevrDownload ([string]$context.download)
    return $true
    } finally { if ($gameLock) { $gameLock.Dispose() } }
}
function Copy-MevrAsset([string]$Url,[string]$Target,[bool]$LocalFeed) {
    if ($LocalFeed) {
        if (-not [IO.Path]::IsPathRooted($Url) -or -not (Test-Path -LiteralPath $Url -PathType Leaf)) { throw 'Local feed asset is missing.' }
        Copy-Item -LiteralPath $Url -Destination $Target
    } else {
        $uri=$null
        if (-not [Uri]::TryCreate($Url,[UriKind]::Absolute,[ref]$uri) -or $uri.Scheme -ne 'https' -or $uri.Host -ne 'github.com') { throw 'Invalid release asset URL.' }
        Invoke-WebRequest -Uri $uri.AbsoluteUri -Headers @{'User-Agent'='MirrorsEdgeVR-Updater'} -UseBasicParsing -OutFile $Target -TimeoutSec 60
    }
}
function Install-MevrUpdate([string]$Root,$Release,[string]$Version,[bool]$LocalFeed,[string]$TestConfigDir,[string]$TestDesktopDirectory,[string]$TestFault) {
    $root=[IO.Path]::GetFullPath($Root)
    $statePath=Join-Path $root 'build\installed-vr\state.json'
    if (-not (Test-Path -LiteralPath $statePath -PathType Leaf)) { throw 'Install the mod before applying an update.' }
    $state=Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    $game=[IO.Path]::GetFullPath([string]$state.Game)
    if (-not (Test-Path -LiteralPath (Join-Path $game 'Binaries\MirrorsEdge.exe') -PathType Leaf)) { throw 'Installed game folder is unavailable.' }
    $gameLock=[IO.File]::Open((Join-Path $game 'Binaries\MirrorsEdge.exe'),[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::None)
    try {
    if (@(Get-Process -Name MirrorsEdge,mevr_host,MirrorsEdgeVR -ErrorAction SilentlyContinue).Count) { throw 'Close the launcher, game and VR host before updating.' }
    $dll=Join-Path $game 'Binaries\d3d9.dll'; $marker="$dll.mevr-installed"
    if (-not (Test-Path -LiteralPath $dll -PathType Leaf) -or -not (Test-Path -LiteralPath $marker -PathType Leaf)) { throw 'Installed VR DLL or ownership marker is missing.' }
    $dllHash=(Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash
    if ($dllHash -ine [string]$state.DllHash -or $dllHash -ine ([IO.File]::ReadAllText($marker).Trim())) { throw 'Installed DLL is not the recorded VR DLL; update cancelled.' }
    if ([string]$state.DllHash -notmatch '^[0-9a-f]{64}$' -or [string]$state.HostHash -notmatch '^[0-9a-f]{64}$') { throw 'Installed pair record is damaged.' }
    $oldPinned=Join-Path $root ('build\installed-vr\'+$state.DllHash.Substring(0,16)+'-'+$state.HostHash.Substring(0,16))
    $oldPinnedDll=Join-Path $oldPinned 'game\d3d9.dll'; $oldPinnedHost=Join-Path $oldPinned 'host\mevr_host.exe'
    if (-not (Test-Path -LiteralPath $oldPinnedDll -PathType Leaf) -or -not (Test-Path -LiteralPath $oldPinnedHost -PathType Leaf) -or (Get-FileHash -LiteralPath $oldPinnedDll).Hash -ine $state.DllHash -or (Get-FileHash -LiteralPath $oldPinnedHost).Hash -ine $state.HostHash) { throw 'Installed pinned pair is missing or damaged; update cancelled.' }
    $baseDll=Join-Path $root 'build\game\d3d9.dll'; $baseHost=Join-Path $root 'build\host\mevr_host.exe'
    if (-not (Test-Path -LiteralPath $baseDll -PathType Leaf) -or -not (Test-Path -LiteralPath $baseHost -PathType Leaf)) { throw 'Installed base pair is missing; update cancelled.' }
    $customPair=((Get-FileHash -LiteralPath $baseDll).Hash -ine $state.DllHash -or (Get-FileHash -LiteralPath $baseHost).Hash -ine $state.HostHash)
    . (Join-Path $root 'tools\Find-MirrorsEdge.ps1')
    $config=if ($TestConfigDir) { [IO.Path]::GetFullPath($TestConfigDir) } else { [IO.Path]::GetFullPath((Get-MirrorsEdgeConfigDir)) }
    $desktop=if ($TestDesktopDirectory) { [IO.Path]::GetFullPath($TestDesktopDirectory) } else { [Environment]::GetFolderPath('DesktopDirectory') }
    if ($TestConfigDir -or $TestDesktopDirectory) {
        $temp=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')+'\'
        foreach ($p in $root,$game,$config,$desktop) { if (-not $p.StartsWith($temp,[StringComparison]::OrdinalIgnoreCase)) { throw 'Test paths must be inside the temporary directory.' } }
    }
    if ($TestFault -and (-not $LocalFeed -or -not $TestConfigDir -or -not $TestDesktopDirectory -or $TestFault -notin @('FailAfterFirstFile','CrashAfterFirstFile','FailAfterInstall'))) { throw 'Invalid or non-isolated test fault.' }
    $zipName="MirrorsEdgeVR-v$Version.zip"; $sumName="$zipName.sha256"
    $zipAsset=@($Release.assets | Where-Object { $_.name -ceq $zipName }); $sumAsset=@($Release.assets | Where-Object { $_.name -ceq $sumName })
    if ($zipAsset.Count -ne 1 -or $sumAsset.Count -ne 1) { throw 'Release assets are missing or ambiguous.' }
    $tempRoot=Join-Path ([IO.Path]::GetTempPath()) ('mevr-update-download-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force $tempRoot | Out-Null
    $archivePath=Join-Path $tempRoot $zipName; $sumPath=Join-Path $tempRoot $sumName; $extract=Join-Path $tempRoot 'extract'
    if (Get-Command Set-MevrUpdateStatus -ErrorAction SilentlyContinue) { Set-MevrUpdateStatus "Downloading v$Version..." }
    Copy-MevrAsset ([string]$zipAsset[0].browser_download_url) $archivePath $LocalFeed
    Copy-MevrAsset ([string]$sumAsset[0].browser_download_url) $sumPath $LocalFeed
    $sumText=[IO.File]::ReadAllText($sumPath).Trim()
    if ($sumText -notmatch '^([0-9A-Fa-f]{64})(?:\s+\*?[^\r\n]+)?$') { throw 'Invalid SHA-256 file.' }
    $expected=$Matches[1]; if ((Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash -ine $expected) { throw 'Downloaded update failed SHA-256 verification.' }
    if (Get-Command Set-MevrUpdateStatus -ErrorAction SilentlyContinue) { Set-MevrUpdateStatus "Installing v$Version..." }
    New-Item -ItemType Directory -Force $extract | Out-Null
    $archive=[IO.Compression.ZipFile]::OpenRead($archivePath)
    $relativeFiles=New-Object 'System.Collections.Generic.List[string]'
    try {
        Test-MevrZipEntries $archive
        $allowedReleaseFiles=@('MirrorsEdgeVR.exe','installed_vr.ps1','install.ps1','Install-MirrorEdgeVR.cmd','Launch-MirrorEdgeVR.cmd','Uninstall-MirrorEdgeVR.cmd','Update-MirrorEdgeVR.cmd','VERSION','LICENSE','NOTICE','LICENSES.txt','VIGEMBUS-LICENSE.txt','README.txt','build\game\d3d9.dll','build\host\mevr_host.exe','tools\pair_check.ps1','tools\Find-MirrorsEdge.ps1','tools\VrTutorialText.ps1','tools\headset_test.ps1','tools\Update-MirrorEdgeVR.ps1','tools\UpdateApply.ps1','tools\UpdateZipSafety.ps1','tools\UpdateTransaction.ps1','tools\UpdateChild.ps1','tools\Install-Requirements.ps1','redist\vc_redist.x64.exe','redist\ViGEmBus_1.22.0_x64_x86_arm64.exe')
        foreach ($entry in $archive.Entries) {
            $relative=$entry.FullName.Replace('/','\').TrimEnd('\')
            if ($entry.FullName.EndsWith('/') -or $entry.FullName.EndsWith('\')) { continue }
            if ($allowedReleaseFiles -inotcontains $relative) { throw "Update includes an unmanaged file: $relative" }
            $target=Join-Path $extract $relative
            New-Item -ItemType Directory -Force (Split-Path $target -Parent) | Out-Null
            $input=$entry.Open(); $output=[IO.File]::Open($target,[IO.FileMode]::CreateNew)
            try { $input.CopyTo($output) } finally { $output.Dispose(); $input.Dispose() }
            $relativeFiles.Add($relative)
        }
    } finally { $archive.Dispose() }
    if (-not (Test-Path -LiteralPath (Join-Path $extract 'VERSION') -PathType Leaf) -or ([IO.File]::ReadAllText((Join-Path $extract 'VERSION')).Trim() -cne $Version)) { throw 'Archive version does not match release.' }
    foreach ($required in 'installed_vr.ps1','tools\VrTutorialText.ps1','build\game\d3d9.dll','build\host\mevr_host.exe') { if (-not (Test-Path -LiteralPath (Join-Path $extract $required) -PathType Leaf)) { throw "Update is missing $required" } }
    $journal=Get-MevrJournalDirectory $root; $journalFile=Join-Path $journal 'journal.json'
    if (Test-Path -LiteralPath $journalFile) {
        $oldJournal=Get-Content -LiteralPath $journalFile -Raw | ConvertFrom-Json
        if (-not $oldJournal.restored) { throw 'An incomplete update needs recovery first.' }
        $archived=Join-Path (Split-Path $journal -Parent) ('done-'+[guid]::NewGuid().ToString('N').Substring(0,12))
        Move-Item -LiteralPath $journal -Destination $archived
    } elseif (Test-Path -LiteralPath $journal) {
        $orphan=Join-Path (Split-Path $journal -Parent) ('orphan-'+[guid]::NewGuid().ToString('N').Substring(0,12))
        Move-Item -LiteralPath $journal -Destination $orphan
    }
    New-Item -ItemType Directory -Force $journal | Out-Null
    $newExpected=(Get-FileHash -LiteralPath (Join-Path $extract 'build\game\d3d9.dll')).Hash
    $newHostExpected=(Get-FileHash -LiteralPath (Join-Path $extract 'build\host\mevr_host.exe')).Hash
    if ($customPair) { $newExpected=[string]$state.DllHash; $newHostExpected=[string]$state.HostHash }
    $tutorial=Join-Path $game 'TdGame\Localization\INT\TdGameUI.int'; $tutorialBackup="$tutorial.mevr-backup"
    $oldTutorial=''; $newTutorial=''; $oldTutorialBackup=''; $newTutorialBackup=''
    if (Test-Path -LiteralPath $tutorialBackup -PathType Leaf) { $oldTutorialBackup=(Get-FileHash -LiteralPath $tutorialBackup).Hash; $newTutorialBackup=$oldTutorialBackup }
    if (Test-Path -LiteralPath $tutorial -PathType Leaf) {
        $oldTutorial=(Get-FileHash -LiteralPath $tutorial).Hash
        $originalPath=$tutorial
        $newTutorialBackup=if ($oldTutorialBackup) { $oldTutorialBackup } else { $oldTutorial }
        . (Join-Path $extract 'tools\VrTutorialText.ps1')
        $original=Read-VrTutText $originalPath
        $converted=Convert-VrMenuCallouts (Convert-VrTutorialText $original.Text)
        $bytes=ConvertTo-VrTutBytes $converted $original.Kind
        $sha=[Security.Cryptography.SHA256]::Create(); try { $newTutorial=[BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-','') } finally { $sha.Dispose() }
    }
    $context=@{root=$root;game=$game;config=$config;desktop=$desktop;oldDll=$dllHash;newDll=$newExpected;oldTutorial=$oldTutorial;newTutorial=$newTutorial;oldTutorialBackup=$oldTutorialBackup;newTutorialBackup=$newTutorialBackup;download=$tempRoot} | ConvertTo-Json
    [IO.File]::WriteAllText((Join-Path $journal 'context.json'),$context,[Text.UTF8Encoding]::new($false))
    $runtime=Join-Path $journal 'runtime'; New-Item -ItemType Directory -Force $runtime | Out-Null
    foreach ($file in 'Update-MirrorEdgeVR.ps1','UpdateApply.ps1','UpdateTransaction.ps1','UpdateZipSafety.ps1','UpdateChild.ps1') { Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $runtime -Force }
    $paths=New-Object 'System.Collections.Generic.List[string]'
    $incomingIndex=0
    foreach ($rel in $relativeFiles) {
        $path=Join-Path $root $rel; $paths.Add($path)
        $incomingPath=Join-Path (Split-Path $path -Parent) ('.mevr-incoming-'+(Split-Path $journal -Leaf)+'-'+$incomingIndex)
        if (Test-Path -LiteralPath $incomingPath) { throw 'Update staging path already exists.' }
        $paths.Add($incomingPath); $incomingIndex++
    }
    $newPinned=Join-Path $root ('build\installed-vr\'+$newExpected.Substring(0,16)+'-'+$newHostExpected.Substring(0,16))
    $key=Split-Path $journal -Leaf
    foreach ($path in @((Join-Path $root 'previous'),$statePath,"$statePath.bak",$newPinned,$dll,"$dll.mevr-backup",$marker,"$dll.mevr-incoming-$key",$tutorial,$tutorialBackup,"$tutorial.mevr-incoming-$key","$tutorialBackup.mevr-incoming-$key")) { $paths.Add($path) }
    $allowed=@($root,$game,$config,$desktop,(Join-Path $env:LOCALAPPDATA 'MeVR'))
    Start-MevrTransaction -JournalDirectory $journal -AllowedRoots $allowed -Paths ($paths.ToArray())
    try {
        if (@(Get-Process -Name MirrorsEdge,mevr_host,MirrorsEdgeVR -ErrorAction SilentlyContinue).Count) { throw 'Close the launcher, game and VR host before updating.' }
        $previous=Join-Path $root 'previous'
        if (Test-Path -LiteralPath $previous) { Remove-Item -LiteralPath $previous -Recurse -Force }
        New-Item -ItemType Directory -Force $previous | Out-Null
        $fileIndex=0
        foreach ($rel in $relativeFiles) {
            $old=Join-Path $root $rel; $oldTarget=Join-Path $previous $rel
            if (Test-Path -LiteralPath $old -PathType Leaf) { New-Item -ItemType Directory -Force (Split-Path $oldTarget -Parent) | Out-Null; Copy-Item -LiteralPath $old -Destination $oldTarget -Force }
            New-Item -ItemType Directory -Force (Split-Path $old -Parent) | Out-Null
            $incoming=Join-Path (Split-Path $old -Parent) ('.mevr-incoming-'+(Split-Path $journal -Leaf)+'-'+$fileIndex)
            Copy-Item -LiteralPath (Join-Path $extract $rel) -Destination $incoming
            if (Test-Path -LiteralPath $old -PathType Leaf) {
                $replace=[IO.File].GetMethod('Replace',[type[]]@([string],[string],[string]))
                $null=$replace.Invoke($null,@([string]$incoming,[string]$old,$null))
            } else { [IO.File]::Move($incoming,$old) }
            $fileIndex++
            if ($fileIndex -eq 1 -and $TestFault -eq 'FailAfterFirstFile') { throw 'Injected update failure.' }
            if ($fileIndex -eq 1 -and $TestFault -eq 'CrashAfterFirstFile') { Stop-Process -Id $PID -Force }
        }
        $installArgs=@('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',(Join-Path $root 'installed_vr.ps1'),'-Install','-Game',$game,'-PairDir',$(if ($customPair) { $oldPinned } else { Join-Path $root 'build' }))
        if ($TestConfigDir) { $installArgs+=@('-ConfigDir',$config) }; if ($TestDesktopDirectory) { $installArgs+=@('-DesktopDirectory',$desktop) }
        $priorInternal=$env:MEVR_UPDATE_INTERNAL; $priorLog=$env:MEVR_UPDATE_CHILD_LOG
        try {
            $env:MEVR_UPDATE_INTERNAL=Split-Path $journal -Leaf; $env:MEVR_UPDATE_CHILD_LOG=Join-Path $tempRoot 'installer-error.txt'
            $childExit=Invoke-MevrGuardedProcess -Executable (Join-Path $env:WINDIR 'System32\WindowsPowerShell\v1.0\powershell.exe') -Arguments $installArgs
            if ($childExit -ne 0) { $detail=if (Test-Path -LiteralPath $env:MEVR_UPDATE_CHILD_LOG) { [IO.File]::ReadAllText($env:MEVR_UPDATE_CHILD_LOG) } else { "exit code $childExit" }; throw "Installer rejected the update: $detail" }
        } finally { $env:MEVR_UPDATE_INTERNAL=$priorInternal; $env:MEVR_UPDATE_CHILD_LOG=$priorLog }
        if ($TestFault -eq 'FailAfterInstall') { throw 'Injected post-install failure.' }
        $newState=Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
        $newDll=$newExpected
        $newHost=$newHostExpected
        $pinned=Join-Path $root ('build\installed-vr\'+$newDll.Substring(0,16)+'-'+$newHost.Substring(0,16))
        if ($newState.Game -ine $game -or $newState.DllHash -ine $newDll -or $newState.HostHash -ine $newHost -or (Get-FileHash -LiteralPath $dll).Hash -ine $newDll -or ([IO.File]::ReadAllText($marker).Trim()) -ine $newDll -or (Get-FileHash -LiteralPath (Join-Path $pinned 'host\mevr_host.exe')).Hash -ine $newHost) { throw 'Installed update identity mismatch.' }
        Complete-MevrTransaction -JournalDirectory $journal
    } catch {
        $failure=$_
        try { $null=Restore-MevrPendingUpdate $root -GameLockHeld } catch { throw "Update failed and recovery also failed: $failure / $_" }
        throw $failure
    }
    } finally { if ($tempRoot) { Remove-MevrDownload $tempRoot }; $gameLock.Dispose() }
}
