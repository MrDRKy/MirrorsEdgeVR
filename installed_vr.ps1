[CmdletBinding(DefaultParameterSetName = 'Launch')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Install')][switch]$Install,
    [Parameter(Mandatory, ParameterSetName = 'Uninstall')][switch]$Uninstall,
    [Parameter(ParameterSetName = 'Install')][Parameter(ParameterSetName = 'Uninstall')][string]$Game = '',
    [Parameter(ParameterSetName = 'Install')][string]$PairDir,
    [Parameter(ParameterSetName = 'Install')][Parameter(ParameterSetName = 'Uninstall')][string]$DesktopDirectory = [Environment]::GetFolderPath('DesktopDirectory'),
    [Parameter(ParameterSetName = 'Install')][switch]$ReplaceExistingDll,
    [Parameter(ParameterSetName = 'Uninstall')][switch]$RemoveSavedBuilds,
    # для тестов: папка настроек игры (Documents\EA Games\Mirror's Edge\TdGame\Config)
    [Parameter(ParameterSetName = 'Install')][Parameter(ParameterSetName = 'Uninstall')][string]$ConfigDir = ''
)
$ErrorActionPreference = 'Stop'
$storage = Join-Path $PSScriptRoot 'build\installed-vr'
$statePath = Join-Path $storage 'state.json'
$pairCheck = Join-Path $PSScriptRoot 'tools\pair_check.ps1'
$finder = Join-Path $PSScriptRoot 'tools\Find-MirrorsEdge.ps1'
$gamePathFile = Join-Path $env:LOCALAPPDATA 'MeVR\game_path.txt'
$vcLink = 'https://aka.ms/vs/17/release/vc_redist.x64.exe'
$vigemLink = 'https://github.com/nefarius/ViGEmBus/releases/latest'
if (Test-Path -LiteralPath $finder) { . $finder }
if (-not $ConfigDir) {
    $ConfigDir = if (Get-Command Get-MirrorsEdgeConfigDir -ErrorAction SilentlyContinue) { Get-MirrorsEdgeConfigDir }
                 else { Join-Path $env:USERPROFILE "Documents\EA Games\Mirror's Edge\TdGame\Config" }
}

function Hash-File([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}

function Get-InstalledPairPath([string]$DllHash, [string]$HostHash) {
    if ($DllHash -notmatch '^[0-9a-f]{64}$' -or $HostHash -notmatch '^[0-9a-f]{64}$') {
        throw 'The install record is damaged. Run Install-MirrorEdgeVR.cmd again.'
    }
    Join-Path $storage ($DllHash.Substring(0, 16) + '-' + $HostHash.Substring(0, 16))
}

function Check-Pair([string]$Path, [string]$GamePath, [switch]$Installed) {
    & $pairCheck -PairDir $Path -Game $GamePath -RequireInstallMatch:$Installed
    if ($LASTEXITCODE -ne 0) { throw 'The VR files did not pass the check. Run Install-MirrorEdgeVR.cmd again.' }
}

function Check-Game([string]$GamePath) {
    if (-not (Test-Path -LiteralPath (Join-Path $GamePath 'Binaries\MirrorsEdge.exe') -PathType Leaf)) {
        throw "MirrorsEdge.exe was not found in $GamePath\Binaries."
    }
}

function Read-YesNo([string]$Question) {
    # The launcher starts this script with -NonInteractive: Read-Host would throw there (and the launcher would show an error after a successful uninstall).
    if ([Console]::IsInputRedirected -or -not [Environment]::UserInteractive -or ([Environment]::GetCommandLineArgs() -contains '-NonInteractive')) { return $false }
    return ((Read-Host "$Question [y/N]") -match '^\s*(y|yes)\s*$')
}

# VC++ 2015-2022 x64: хост собран с /MD (openxr_loader.lib тоже /MD), без рантайма не стартует.
function Test-VcRuntime {
    foreach ($k in 'HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\X64', 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\VisualStudio\14.0\VC\Runtimes\X64') {
        try { if ((Get-ItemProperty -LiteralPath $k -ErrorAction Stop).Installed -eq 1) { return $true } } catch {}
    }
    $sys = if ([Environment]::Is64BitProcess) { Join-Path $env:WINDIR 'System32' } else { Join-Path $env:WINDIR 'Sysnative' }
    return (@('vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll') | Where-Object { -not (Test-Path -LiteralPath (Join-Path $sys $_)) }).Count -eq 0
}

function Test-ViGEmBus { return [bool](Get-Service -Name ViGEmBus -ErrorAction SilentlyContinue) }

$mutex = [Threading.Mutex]::new($false, 'Local\MirrorEdgeVRInstallAndLaunch')
$locked = $false
$updateGuard = $null; $updateGuardLocked = $false
try {
    $sha=[Security.Cryptography.SHA256]::Create()
    try { $updateKey=[BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes([IO.Path]::GetFullPath($PSScriptRoot).TrimEnd('\','/').ToLowerInvariant()))).Replace('-','').Substring(0,24) } finally { $sha.Dispose() }
    $insideUpdate=$Install -and $env:MEVR_UPDATE_INTERNAL -ceq $updateKey
    if (-not $insideUpdate) {
        $updateGuard=[Threading.Mutex]::new($false,"Local\MirrorEdgeVRUpdate-$updateKey")
        try { $updateGuardLocked=$updateGuard.WaitOne(0) } catch [Threading.AbandonedMutexException] { $updateGuardLocked=$true }
        if (-not $updateGuardLocked) { throw 'An update is in progress. Wait for it to finish.' }
        $journal=Join-Path $env:LOCALAPPDATA "MeVR\tx\$updateKey\journal.json"
        if (Test-Path -LiteralPath $journal -PathType Leaf) {
            try { $pending=Get-Content -LiteralPath $journal -Raw | ConvertFrom-Json } catch { throw 'The update journal is damaged; do not launch until it is recovered.' }
            if (-not $pending.restored) { throw 'An interrupted update needs recovery. Open MirrorsEdgeVR.exe first.' }
        }
    }
    try { $locked = $mutex.WaitOne(0) }
    catch [Threading.AbandonedMutexException] { $locked = $true }
    if (-not $locked) { throw "Mirror's Edge VR install or launch is already running." }
    $previous = $null
    if (Test-Path -LiteralPath $statePath -PathType Leaf) {
        try { $previous = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json }
        catch {
            if (-not ($Install -or $Uninstall)) { throw 'The install record is damaged. Run Install-MirrorEdgeVR.cmd again.' }
        }
    }
    if (-not ($Install -or $Uninstall)) {
        if (-not $previous) { throw 'Run Install-MirrorEdgeVR.cmd first.' }
        Check-Game $previous.Game
        $pinned = Get-InstalledPairPath $previous.DllHash $previous.HostHash
        $hostExe = Join-Path $pinned 'host\mevr_host.exe'
        Check-Pair $pinned $previous.Game -Installed
        if ((Hash-File (Join-Path $pinned 'game\d3d9.dll')) -ne $previous.DllHash -or (Hash-File $hostExe) -ne $previous.HostHash) {
            throw 'The saved VR files were changed. Run Install-MirrorEdgeVR.cmd again.'
        }
        if (-not (Test-VcRuntime)) { throw "Microsoft Visual C++ Redistributable 2015-2022 (x64) is required. Install it from $vcLink and start again." }
        if (-not (Test-ViGEmBus)) { Write-Warning "ViGEmBus driver is not installed: stick and buttons will not work in game. Get it from $vigemLink" }
        & (Join-Path $PSScriptRoot 'tools\headset_test.ps1') -Puppet -WideFov -HostExe $hostExe -Game $previous.Game
        exit $LASTEXITCODE
    }

    if (@(Get-Process -Name MirrorsEdge, mevr_host -ErrorAction SilentlyContinue).Count -gt 0) {
        throw "Close Mirror's Edge and the VR host first."
    }
    $shortcutPath = Join-Path $DesktopDirectory "Mirror's Edge VR.lnk"
    $legacyLauncher = Join-Path $PSScriptRoot 'Launch-MirrorEdgeVR.cmd'
    $guiLauncher = Join-Path $PSScriptRoot 'MirrorsEdgeVR.exe'
    $launcher = if (Test-Path -LiteralPath $guiLauncher -PathType Leaf) { $guiLauncher } else { $legacyLauncher }

    if ($Uninstall) {
        if (-not $Game -and $previous -and $previous.Game) { $Game = $previous.Game }
        if (-not $Game -and (Get-Command Get-MirrorsEdgeSavedPath -ErrorAction SilentlyContinue)) { $Game = Get-MirrorsEdgeSavedPath }
        if (-not $Game) { throw 'No install record found. Pass the game folder: Uninstall-MirrorEdgeVR.cmd -Game "<folder>"' }
        Check-Game $Game
        $remove = @{ Game = $Game; Uninstall = $true; ConfigDir = $ConfigDir }
        if ($previous -and $previous.DllHash -and $previous.HostHash) {
            try { $remove.Dll = Join-Path (Get-InstalledPairPath $previous.DllHash $previous.HostHash) 'game\d3d9.dll' } catch {}
        }
        & (Join-Path $PSScriptRoot 'install.ps1') @remove
        if (Test-Path -LiteralPath $DesktopDirectory -PathType Container) {
            $shell=New-Object -ComObject WScript.Shell
            foreach ($entry in @(Get-ChildItem -LiteralPath $DesktopDirectory -Filter "Mirror's Edge VR*.lnk" -File)) {
                if ($entry.Name -notmatch "^Mirror's Edge VR(?: \([1-9][0-9]*\))?\.lnk$") { continue }
                $sc=$shell.CreateShortcut($entry.FullName)
                if ($sc.TargetPath -eq $guiLauncher -or $sc.TargetPath -eq $legacyLauncher) { Remove-Item -LiteralPath $entry.FullName -Force; Write-Host 'Desktop shortcut removed.' }
            }
        }
        if (Test-Path -LiteralPath $gamePathFile) { Remove-Item -LiteralPath $gamePathFile -Force }
        if (Test-Path -LiteralPath $storage) {
            if ($RemoveSavedBuilds -or (Read-YesNo "Also delete the saved copy of the VR files ($storage)?")) {
                Remove-Item -LiteralPath $storage -Recurse -Force
                Write-Host 'Saved VR files deleted.'
            } else {
                if (Test-Path -LiteralPath $statePath) { Remove-Item -LiteralPath $statePath -Force }
                Write-Host "Saved VR files kept in $storage (you can delete this folder)."
            }
        }
        Write-Host "Mirror's Edge VR was uninstalled. The game itself was not changed otherwise."
        exit 0
    }

    # --- Install: game folder ---
    $gameSource = ''
    if (-not $Game -and $previous -and $previous.Game -and (Test-Path -LiteralPath (Join-Path $previous.Game 'Binaries\MirrorsEdge.exe'))) {
        $Game = $previous.Game
        Write-Host "Game folder (from the previous install): $Game"
        Write-Host '  To use another folder: Install-MirrorEdgeVR.cmd -Game "<game folder>"'
    }
    if (-not $Game -and (Get-Command Get-MirrorsEdgeSavedPath -ErrorAction SilentlyContinue)) {
        $Game = Get-MirrorsEdgeSavedPath
        if ($Game) { Write-Host "Game folder (saved): $Game" }
    }
    if (-not $Game) {
        if (-not (Get-Command Select-MirrorsEdgeInteractive -ErrorAction SilentlyContinue)) { throw 'Game folder not given: Install-MirrorEdgeVR.cmd -Game "<game folder>"' }
        if ([Console]::IsInputRedirected) {
            $all = @(Find-MirrorsEdge)
            if ($all.Count -ne 1) { throw 'Game folder not found or ambiguous: Install-MirrorEdgeVR.cmd -Game "<game folder>"' }
            $sel = $all[0]
        } else { $sel = Select-MirrorsEdgeInteractive }
        if (-not $sel) { throw 'No game folder selected. Installation cancelled.' }
        $Game = $sel.Path; $gameSource = $sel.Source
    }
    if ((Get-Command Test-MirrorsEdgeEaOnly -ErrorAction SilentlyContinue) -and (Test-MirrorsEdgeEaOnly $gameSource)) {
        Write-Warning "EA app version may not be supported; Steam/GOG recommended."
    }

    if (-not $PairDir) { $PairDir = Join-Path $PSScriptRoot 'build' }
    $Game = (Resolve-Path -LiteralPath $Game).Path
    $PairDir = (Resolve-Path -LiteralPath $PairDir).Path
    Check-Game $Game
    Check-Pair $PairDir $Game
    $shortcutPath = Join-Path (Resolve-Path -LiteralPath $DesktopDirectory).Path "Mirror's Edge VR.lnk"
    if (-not (Test-Path -LiteralPath $launcher -PathType Leaf)) { throw "Launcher not found: $launcher." }

    $sourceDll = Join-Path $PairDir 'game\d3d9.dll'
    $sourceHost = Join-Path $PairDir 'host\mevr_host.exe'
    $dllHash = Hash-File $sourceDll
    $hostHash = Hash-File $sourceHost
    $target = Join-Path $Game 'Binaries\d3d9.dll'
    $installedHash = if (Test-Path -LiteralPath $target -PathType Leaf) { Hash-File $target }
    $markerHash = if (Test-Path -LiteralPath "$target.mevr-installed" -PathType Leaf) { ([IO.File]::ReadAllText("$target.mevr-installed")).Trim() }
    if ($installedHash -and $installedHash -ne $dllHash -and $installedHash -ne $markerHash -and
        -not ($previous.Game -eq $Game -and $previous.DllHash -eq $installedHash) -and -not $ReplaceExistingDll) {
        throw ("Another d3d9.dll (probably another mod) is already in $Game\Binaries.`n" +
            'To replace it (a backup is kept and restored on uninstall) run: Install-MirrorEdgeVR.cmd -ReplaceExistingDll')
    }

    $pinned = Get-InstalledPairPath $dllHash $hostHash
    New-Item -ItemType Directory -Force -Path "$pinned\game", "$pinned\host" | Out-Null
    foreach ($file in @('game\d3d9.dll', 'host\mevr_host.exe')) {
        $expected = if ($file -eq 'game\d3d9.dll') { $dllHash } else { $hostHash }
        $dest = Join-Path $pinned $file
        if (-not (Test-Path -LiteralPath $dest -PathType Leaf) -or (Hash-File $dest) -ne $expected) {
            Copy-Item -LiteralPath (Join-Path $PairDir $file) -Destination $dest -Force
        }
        if ((Hash-File $dest) -ne $expected) { throw 'The VR files changed while copying. Run the installer again.' }
    }

    $shell = New-Object -ComObject WScript.Shell
    if (-not $insideUpdate) {
        $owned=$null
        foreach ($entry in @(Get-ChildItem -LiteralPath $DesktopDirectory -Filter "Mirror's Edge VR*.lnk" -File)) {
            if ($entry.Name -notmatch "^Mirror's Edge VR(?: \([1-9][0-9]*\))?\.lnk$") { continue }
            $existing=$shell.CreateShortcut($entry.FullName)
            if ($existing.TargetPath -eq $launcher -or $existing.TargetPath -eq $legacyLauncher) { $owned=$entry.FullName; break }
        }
        if ($owned) { $shortcutPath=$owned } else {
            for ($number=0; $number -lt 1000; $number++) {
                $name=if ($number -eq 0) { "Mirror's Edge VR.lnk" } else { "Mirror's Edge VR ($number).lnk" }
                $candidate=Join-Path $DesktopDirectory $name
                if (-not (Test-Path -LiteralPath $candidate)) { $shortcutPath=$candidate; break }
            }
            if ($number -ge 1000) { throw 'Could not find an available desktop shortcut name.' }
        }
    }
    $shortcut = $shell.CreateShortcut($shortcutPath)
    $updateGame = $previous.Game -ne $Game -or $previous.DllHash -ne $dllHash -or $installedHash -ne $dllHash
    $updateState = $updateGame -or $previous.HostHash -ne $hostHash
    $tutorial = Join-Path $Game 'TdGame\Localization\INT\TdGameUI.int'
    $restore = @{}
    $files = if ($insideUpdate) { @($statePath) } else { @($shortcutPath, $statePath, $gamePathFile) }
    if ($updateGame -and -not $insideUpdate) {
        $files += @($target, "$target.mevr-backup", "$target.mevr-installed",
            (Join-Path $ConfigDir 'TdEngine.ini'), (Join-Path $ConfigDir 'TdEngine.ini.mevr-backup'),
            (Join-Path $ConfigDir 'TdHudEffects.ini'), (Join-Path $ConfigDir 'TdHudEffects.ini.mevr-backup'),
            (Join-Path $ConfigDir 'TdHudEffects.ini.mevr-created'), $tutorial, "$tutorial.mevr-backup")
    }
    foreach ($file in $files) {
        $restore[$file] = if (Test-Path -LiteralPath $file -PathType Leaf) { ,([IO.File]::ReadAllBytes($file)) }
    }
    try {
        if ($updateGame) {
            $backup = Join-Path $storage ('backups\' + [Guid]::NewGuid().ToString('N'))
            $installGame = @{
                Game = $Game
                Dll = Join-Path $pinned 'game\d3d9.dll'
                BackupDir = $backup
                ConfigDir = $ConfigDir
                KeepGameSettings = ($previous.Game -eq $Game -or $installedHash -eq $dllHash)
            }
            & (Join-Path $PSScriptRoot 'install.ps1') @installGame
        }
        Check-Pair $pinned $Game -Installed
        if (-not $insideUpdate -and $shortcut.TargetPath -ne $launcher) {
            $shortcut.TargetPath = $launcher
            $shortcut.WorkingDirectory = $PSScriptRoot
            $shortcut.Save()
        }
        if ($updateState) {
            $state = @{Game = $Game; DllHash = $dllHash; HostHash = $hostHash} | ConvertTo-Json
            $tempState = Join-Path $storage 'state.new'
            [IO.File]::WriteAllText($tempState, $state, [Text.UTF8Encoding]::new($false))
            if (Test-Path -LiteralPath $statePath) { [IO.File]::Replace($tempState, $statePath, "$statePath.bak") }
            else { [IO.File]::Move($tempState, $statePath) }
        }
        # путь игры для запуска разработческими скриптами (run_me_vr.bat, headset_test.ps1)
        if (-not $insideUpdate) {
            New-Item -ItemType Directory -Force -Path (Split-Path $gamePathFile) | Out-Null
            [IO.File]::WriteAllText($gamePathFile, $Game, [Text.UTF8Encoding]::new($false))
        }
    } catch {
        foreach ($file in $restore.Keys) {
            try {
                if ($null -ne $restore[$file]) { [IO.File]::WriteAllBytes($file, [byte[]]$restore[$file]) }
                elseif (Test-Path -LiteralPath $file -PathType Leaf) { Remove-Item -LiteralPath $file -Force }
            } catch { Write-Warning "Could not restore $file. $_" }
        }
        throw
    }

    # --- Requirements (do not block the install) ---
    $missing = @()
    if (-not (Test-VcRuntime)) {
        $missing += "Microsoft Visual C++ Redistributable 2015-2022 (x64): $vcLink"
    }
    if (-not (Test-ViGEmBus)) {
        Write-Host ''
        Write-Host 'ViGEmBus driver is not installed. Without it the stick and buttons do not work in game.'
        $redist = @(Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'redist') -Filter 'ViGEmBus*.exe' -ErrorAction SilentlyContinue)
        if ($redist.Count -gt 0 -and (Read-YesNo "Run the bundled driver installer $($redist[0].Name) now?")) {
            Start-Process -FilePath $redist[0].FullName -Wait
        }
        if (-not (Test-ViGEmBus)) { $missing += "ViGEmBus driver (stick and buttons): $vigemLink" }
    }
    Write-Host ''
    Write-Host "Done. Start Mirror's Edge VR with the desktop shortcut: $shortcutPath"
    if ($missing.Count -gt 0) {
        Write-Host ''
        Write-Host '=================================================================='
        Write-Host ' BEFORE PLAYING, INSTALL:'
        foreach ($m in $missing) { Write-Host "  - $m" }
        Write-Host '=================================================================='
    }
    exit 0
} catch {
    if ($insideUpdate -and $env:MEVR_UPDATE_CHILD_LOG) { try { [IO.File]::WriteAllText($env:MEVR_UPDATE_CHILD_LOG,$_.Exception.Message,[Text.UTF8Encoding]::new($false)) } catch {} }
    Write-Host $_.Exception.Message
    exit 1
} finally {
    if ($locked) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
    if ($updateGuardLocked) { $updateGuard.ReleaseMutex() }
    if ($updateGuard) { $updateGuard.Dispose() }
}
