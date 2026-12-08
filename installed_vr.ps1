[CmdletBinding(DefaultParameterSetName = 'Launch')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Install')][switch]$Install,
    [Parameter(Mandatory, ParameterSetName = 'Uninstall')][switch]$Uninstall,
    [Parameter(Mandatory, ParameterSetName = 'Requirements')][switch]$RequirementsOnly,
    [Parameter(ParameterSetName = 'Install')][Parameter(ParameterSetName = 'Uninstall')][string]$Game = '',
    [Parameter(ParameterSetName = 'Install')][string]$PairDir,
    [Parameter(ParameterSetName = 'Install')][Parameter(ParameterSetName = 'Uninstall')][string]$DesktopDirectory = [Environment]::GetFolderPath('DesktopDirectory'),
    [Parameter(ParameterSetName = 'Install')][switch]$ReplaceExistingDll,
    [Parameter(ParameterSetName = 'Install')][switch]$InstallRequirements,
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

function Get-ProfileDefaults {
    return [ordered]@{
        'params_live.txt' = @'
wallKickCling = 0.8
rollSpin = true
rollMinFall = 4
grip.shift_cm = -20
weapon.weight.on = true
weapon.support.on = true
weapon.recoil.on = true
weapon.recoil.scale = 2
weapon.recoil.random = 3
weapon.pickupRadius = 55
weapon.scope.back = 90
weapon.scope.up = 9
weapon.TdWeapon_Pistol_Colt1911.pitch_deg = 8
weapon.TdWeapon_Pistol_Colt1911.yaw_deg = 0
meshBack_cm = 26
arms.length_pct = 115
arms.shoulderHeight_cm = -5
arms.raise_cm = 12
arms.recenter_s = 2
arms.yawFree_deg = 20
arms.ikSpeed_pct = 200
hands.offF_cm = -6.5
hands.offN_cm = -4.5
hands.offS_cm = 0.5
hands.pitch_deg = -5
hands.yaw_deg = 10
hands.roll_deg = -10
hands.scale_pct = 110
arms.neckBack_cm = 7
arms.neckDown_cm = 8
turn.smooth = true
turn.snapAngleDeg = 60
turn.smoothSpeedDeg = 180
button.direct = 0
'@
        'menu_host.txt' = @'
host.hands = 0
host.haptics = 1
host.haptic_amp = 100
host.spec_every = 4
host.cine_mode = 0
host.cine_shade = 1
host.cine_skip_s = 0.8
host.cine_free_deg = 15
host.cine_tau = 0.6
host.cine_speed = 45
host.cine_debug_calib = 0
host.cine_calib = 0
host.cine_frame_head = 1
host.cine_frame = 1
host.cine_radius_m = 0.15
host.cine_free_radius_m = 2
host.cine_max_off_deg = 30
host.cine_recenter_s = 1
host.hand_px = 0
host.hand_py = 0
host.hand_pz = 0
host.hand_rx = 0
host.hand_ry = 0
host.hand_rz = 0
'@
        'cine_modes.ini' = @'
scene.Tutorial_Spt.InterpData = 1
scene.Edge_Pt2_Spt.InterpData_8 = 1
scene.Edge_Pt2_Spt.InterpData_13 = 1
scene.Escape_Off_CS.InterpData_8 = 1
scene.Subway_MoPu_Spt.InterpData_8 = 2
scene.Tutorial_p.Short_CS.InterpData_8 = 2
'@
        'glass.ini' = @'
contactR=120
punch=200
txyMin=120
txyFrac=0.5
extFrac=0.6
extNear=60
enteredWin=0.25
ram=350
ramHold=0.25
handStill=120
walk=150
cooldown=0.4
holdReset=2.0
teleport=1500
'@
        'cineanchor.on' = ''
        'doorkick.off' = ''
        'rollmesh.on' = ''
        'zipclose.on' = ''
        'swing.throw' = '1'
        'language.txt' = 'english'
    }
}

function Initialize-ProfileAfterUpdate {
    $dir = Split-Path $gamePathFile
    $marker = Join-Path $dir 'profile-defaults-013.applied'
    if (Test-Path -LiteralPath $marker) { return }
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $defaults = Get-ProfileDefaults
    foreach ($name in $defaults.Keys) {
        $path = Join-Path $dir $name
        $backup = "$path.pre-013"
        $exists = Test-Path -LiteralPath $path -PathType Leaf
        if ($exists -and -not (Test-Path -LiteralPath $backup)) { Copy-Item -LiteralPath $path -Destination $backup }
        if (-not $exists) { [IO.File]::WriteAllText($path,$defaults[$name],[Text.UTF8Encoding]::new($false)); continue }
        if ($name -notin @('params_live.txt','menu_host.txt')) { continue }
        $current=[IO.File]::ReadAllText($path)
        $known=@{}
        foreach ($line in ($current -split "`r?`n")) { if ($line -match '^\s*([^#=]+?)\s*=') { $known[$matches[1].Trim()]=$true } }
        $result=New-Object 'System.Collections.Generic.List[string]'
        foreach ($line in ($current -split "`r?`n")) {
            if ($name -eq 'menu_host.txt' -and $line -match '^\s*host\.hands\s*=') { continue }
            if ($line -ne '') { $result.Add($line) }
        }
        if ($name -eq 'menu_host.txt') { $result.Add('host.hands = 0'); $known['host.hands']=$true }
        foreach ($line in ($defaults[$name] -split "`r?`n")) {
            if ($line -match '^\s*([^#=]+?)\s*=' -and -not $known.ContainsKey($matches[1].Trim())) { $result.Add($line); $known[$matches[1].Trim()]=$true }
        }
        $temp="$path.pending-013"
        [IO.File]::WriteAllText($temp,($result -join "`n")+"`n",[Text.UTF8Encoding]::new($false))
        Move-Item -LiteralPath $temp -Destination $path -Force
    }
    [IO.File]::WriteAllText($marker,'1',[Text.UTF8Encoding]::new($false))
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
if ($RequirementsOnly) {
    . (Join-Path $PSScriptRoot 'tools\Install-Requirements.ps1')
    $missing=@(Install-MevrRequirements (Join-Path $PSScriptRoot 'redist'))
    if ($missing.Count) { Write-Host 'BEFORE PLAYING, INSTALL:'; $missing | ForEach-Object { Write-Host $_ }; exit 1 }
    exit 0
}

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
        Initialize-ProfileAfterUpdate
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
    $shortcut = $shell.CreateShortcut($shortcutPath)
    $updateGame = $previous.Game -ne $Game -or $previous.DllHash -ne $dllHash -or $installedHash -ne $dllHash
    $updateState = $updateGame -or $previous.HostHash -ne $hostHash
    $tutorial = Join-Path $Game 'TdGame\Localization\INT\TdGameUI.int'
    # First installation only: reviewed snapshot of player settings, never overwrite an existing profile.
    $profileDir = Split-Path $gamePathFile
    $seedProfile = -not $insideUpdate -and -not (Test-Path -LiteralPath (Join-Path $profileDir 'params_live.txt')) -and -not (Test-Path -LiteralPath (Join-Path $profileDir 'menu_host.txt'))
    $profileDefaults = Get-ProfileDefaults
    $restore = @{}
    $files = if ($insideUpdate) { @($statePath) } else { @($shortcutPath, $statePath, $gamePathFile) }
    if ($updateGame -and -not $insideUpdate) {
        $files += @($target, "$target.mevr-backup", "$target.mevr-installed",
            (Join-Path $ConfigDir 'TdEngine.ini'), (Join-Path $ConfigDir 'TdEngine.ini.mevr-backup'),
            (Join-Path $ConfigDir 'TdHudEffects.ini'), (Join-Path $ConfigDir 'TdHudEffects.ini.mevr-backup'),
            (Join-Path $ConfigDir 'TdHudEffects.ini.mevr-created'), $tutorial, "$tutorial.mevr-backup")
    }
    if ($seedProfile) { foreach ($name in $profileDefaults.Keys) { $files += (Join-Path $profileDir $name) } }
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
        if ($seedProfile) {
            New-Item -ItemType Directory -Force -Path $profileDir | Out-Null
            foreach ($name in $profileDefaults.Keys) {
                $path = Join-Path $profileDir $name
                if (-not (Test-Path -LiteralPath $path)) {
                    [IO.File]::WriteAllText($path, $profileDefaults[$name], [Text.UTF8Encoding]::new($false))
                }
            }
        }
        if (-not $insideUpdate -and ($shortcut.TargetPath -ne $launcher -or $shortcut.Arguments -ne '' -or $shortcut.WorkingDirectory -ne $PSScriptRoot)) {
            $shortcut.TargetPath = $launcher
            $shortcut.Arguments = ''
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

    # Requirements are installed only on explicit player installation, never during updates or tests.
    $missing = @()
    if ($InstallRequirements -and -not $insideUpdate) {
        . (Join-Path $PSScriptRoot 'tools\Install-Requirements.ps1')
        $missing = @(Install-MevrRequirements (Join-Path $PSScriptRoot 'redist'))
    } else {
        if (-not (Test-VcRuntime)) { $missing += 'Microsoft Visual C++ Redistributable (x64)' }
        if (-not (Test-ViGEmBus)) { $missing += 'ViGEmBus driver (stick and buttons)' }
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
