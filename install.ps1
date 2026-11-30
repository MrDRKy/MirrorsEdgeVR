# Установка/удаление d3d9.dll мода в игру + VR-настройки профиля и VR-подсказки обучения. Python не нужен.
# Сообщения игроку — по-английски. Всё, что меняется, бэкапится один раз (*.mevr-backup) и возвращается при -Uninstall.
param(
    [string]$Game = '',
    [string]$Dll = "$PSScriptRoot\build\game\d3d9.dll",
    [switch]$Uninstall,
    [string]$BackupDir,
    [switch]$KeepGameSettings,
    # для тестов и нестандартных профилей: папка Documents\EA Games\Mirror's Edge\TdGame\Config
    [string]$ConfigDir = ''
)
$ErrorActionPreference = 'Stop'
$finder = Join-Path $PSScriptRoot 'tools\Find-MirrorsEdge.ps1'
$tutorialTool = Join-Path $PSScriptRoot 'tools\VrTutorialText.ps1'
if (Test-Path -LiteralPath $finder) { . $finder }
if (-not $Game) {
    if (-not (Get-Command Resolve-MirrorsEdgeDefault -ErrorAction SilentlyContinue)) { throw 'Game folder not given: pass -Game <folder>.' }
    $Game = Resolve-MirrorsEdgeDefault
}
if (-not $ConfigDir) {
    $ConfigDir = if (Get-Command Get-MirrorsEdgeConfigDir -ErrorAction SilentlyContinue) { Get-MirrorsEdgeConfigDir }
                 else { Join-Path $env:USERPROFILE "Documents\EA Games\Mirror's Edge\TdGame\Config" }
}
$bin = Join-Path $Game 'Binaries'
$target = Join-Path $bin 'd3d9.dll'
$gameBak = "$target.mevr-backup"     # чужая d3d9.dll, что стояла до первой установки
$marker = "$target.mevr-installed"   # SHA256 d3d9.dll, которую поставили мы
$bak = if ($BackupDir) { $BackupDir } else { Join-Path $PSScriptRoot 'build\install-backup' }
$owner = Join-Path $bak 'foreign_d3d9.dll'
$ini = Join-Path $ConfigDir 'TdEngine.ini'
$hud = Join-Path $ConfigDir 'TdHudEffects.ini'
$intFile = Join-Path $Game 'TdGame\Localization\INT\TdGameUI.int'
if (@(Get-Process -Name MirrorsEdge, mevr_host -ErrorAction SilentlyContinue).Count -gt 0) { throw "Mirror's Edge or the VR host is running: close them first." }

function Get-Sha([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash }

# Наши сборки: маркер установки + пара, записанная установщиком игрока (state.json и закреплённые каталоги пар).
function Get-OwnHashes {
    $own = @()
    if (Test-Path -LiteralPath $marker -PathType Leaf) { $own += ([IO.File]::ReadAllText($marker)).Trim() }
    $iv = Join-Path $PSScriptRoot 'build\installed-vr'
    try { $s = Get-Content -LiteralPath (Join-Path $iv 'state.json') -Raw -ErrorAction Stop | ConvertFrom-Json; if ($s.DllHash) { $own += [string]$s.DllHash } } catch {}
    foreach ($d in @(Get-ChildItem -LiteralPath $iv -Directory -ErrorAction SilentlyContinue)) {
        if ($d.Name -match '^([0-9A-Fa-f]{16})-[0-9A-Fa-f]{16}$') { $own += $Matches[1] }
    }
    return $own
}
function Test-Own([string]$Hash, [string[]]$Own) {
    foreach ($o in $Own) { if ($o -and ($Hash -eq $o -or ($o.Length -eq 16 -and $Hash.StartsWith($o, [StringComparison]::OrdinalIgnoreCase)))) { return $true } }
    return $false
}

# Текст с сохранением кодировки байт-в-байт: BOM UTF-16/UTF-8 сохраняется; без BOM — Latin-1 (точный обратный ход для любых байтов; правки ASCII).
function Read-KeepText([string]$Path) {
    $b = [IO.File]::ReadAllBytes($Path)
    if ($b.Length -ge 2 -and $b[0] -eq 0xFF -and $b[1] -eq 0xFE) { return @{ Text = [Text.Encoding]::Unicode.GetString($b, 2, $b.Length - 2); Enc = [Text.Encoding]::Unicode; Bom = [byte[]](0xFF, 0xFE) } }
    if ($b.Length -ge 2 -and $b[0] -eq 0xFE -and $b[1] -eq 0xFF) { return @{ Text = [Text.Encoding]::BigEndianUnicode.GetString($b, 2, $b.Length - 2); Enc = [Text.Encoding]::BigEndianUnicode; Bom = [byte[]](0xFE, 0xFF) } }
    if ($b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF) { return @{ Text = [Text.UTF8Encoding]::new($false).GetString($b, 3, $b.Length - 3); Enc = [Text.UTF8Encoding]::new($false); Bom = [byte[]](0xEF, 0xBB, 0xBF) } }
    $latin = [Text.Encoding]::GetEncoding(28591)
    return @{ Text = $latin.GetString($b); Enc = $latin; Bom = [byte[]]@() }
}
function Write-KeepText([string]$Path, $Info, [string]$Text) {
    $body = $Info.Enc.GetBytes($Text)
    $all = New-Object byte[] ($Info.Bom.Length + $body.Length)
    [Array]::Copy($Info.Bom, 0, $all, 0, $Info.Bom.Length); [Array]::Copy($body, 0, $all, $Info.Bom.Length, $body.Length)
    [IO.File]::WriteAllBytes($Path, $all)
}

if ($Uninstall) {
    # Проверки до любых изменений
    if (Test-Path -LiteralPath $target) {
        $cur = Get-Sha $target
        $mine = (Test-Own $cur (Get-OwnHashes)) -or ((Test-Path -LiteralPath $Dll) -and $cur -eq (Get-Sha $Dll))
        if (-not $mine) { throw "The d3d9.dll in $bin is not from Mirror's Edge VR (another mod?). Nothing was changed." }
    }
    if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Force; Write-Host "Removed $target" }
    if (Test-Path -LiteralPath $gameBak) { Move-Item -LiteralPath $gameBak -Destination $target; Write-Host 'Restored the d3d9.dll that was there before Mirror''s Edge VR.' }
    if (Test-Path -LiteralPath $marker) { Remove-Item -LiteralPath $marker -Force }
    $appId0 = Join-Path $bin 'steam_appid.txt'
    if (Test-Path -LiteralPath "$appId0.mevr-created") { Remove-Item -LiteralPath $appId0, "$appId0.mevr-created" -Force -ErrorAction SilentlyContinue }

    if (-not (Test-Path -LiteralPath $ConfigDir -PathType Container)) {
        Write-Warning "Game settings folder not found: $ConfigDir. Game settings were not restored."
    } else {
        if (Test-Path -LiteralPath "$ini.mevr-backup") {
            if (Test-Path -LiteralPath $ini) {
                # возвращаем только наши ключи: остальные настройки игрок мог поменять после установки
                $orig = Read-KeepText "$ini.mevr-backup"; $cur = Read-KeepText $ini; $txt = $cur.Text
                foreach ($key in 'MaxSmoothedFrameRate', 'TdMotionBlur') {
                    $m = [regex]::Match($orig.Text, "(?m)^$key=([^\r\n]*)")
                    if ($m.Success) { $txt = [regex]::Replace($txt, "(?m)^$key=[^\r\n]*", ("$key=" + $m.Groups[1].Value).Replace('$', '$$')) }
                }
                if ($txt -cne $cur.Text) { Write-KeepText $ini $cur $txt }
            } else { Copy-Item -LiteralPath "$ini.mevr-backup" -Destination $ini }
            Remove-Item -LiteralPath "$ini.mevr-backup" -Force
            Write-Host 'TdEngine.ini: frame cap and motion blur restored.'
        }
        if (Test-Path -LiteralPath "$hud.mevr-backup") {
            [IO.File]::WriteAllBytes($hud, [IO.File]::ReadAllBytes("$hud.mevr-backup")); Remove-Item -LiteralPath "$hud.mevr-backup" -Force
            Write-Host 'TdHudEffects.ini restored.'
        } elseif (Test-Path -LiteralPath "$hud.mevr-created") {
            if (Test-Path -LiteralPath $hud) { Remove-Item -LiteralPath $hud -Force }
            Remove-Item -LiteralPath "$hud.mevr-created" -Force
            Write-Host 'TdHudEffects.ini removed (it was created by Mirror''s Edge VR).'
        }
    }
    if (Test-Path -LiteralPath "$intFile.mevr-backup") {
        if (Test-Path -LiteralPath $tutorialTool) { . $tutorialTool; $null = Invoke-VrTutorialText 'restore' $Game }
        else { [IO.File]::WriteAllBytes($intFile, [IO.File]::ReadAllBytes("$intFile.mevr-backup")) }
        if ((Get-Sha $intFile) -eq (Get-Sha "$intFile.mevr-backup")) { Remove-Item -LiteralPath "$intFile.mevr-backup" -Force }
        Write-Host 'Tutorial texts restored.'
    }
    Write-Host "Mirror's Edge VR removed from $Game"
    exit 0
}

if (-not (Test-Path -LiteralPath $Dll)) { throw "VR build not found: $Dll" }
if (-not (Test-Path -LiteralPath $bin -PathType Container)) { throw "No Binaries folder in $Game" }
New-Item -ItemType Directory -Force $bak | Out-Null
$new = Get-Sha $Dll
$cur = $null
if (Test-Path -LiteralPath $target) {
    $cur = Get-Sha $target
    if ($cur -ne $new -and -not (Test-Own $cur (Get-OwnHashes))) {
        # чужой файл (другой мод) — сохраняем один раз, при удалении вернём
        if (-not (Test-Path -LiteralPath $owner)) { Copy-Item -LiteralPath $target -Destination $owner }
        if (-not (Test-Path -LiteralPath $gameBak)) { Copy-Item -LiteralPath $target -Destination $gameBak }
        Write-Host "Saved the previous d3d9.dll -> $gameBak (restored on uninstall)"
    }
}
$incomingKey=if ($env:MEVR_UPDATE_INTERNAL -match '^[0-9A-F]{24}$') { $env:MEVR_UPDATE_INTERNAL } else { [guid]::NewGuid().ToString('N') }
$incoming="$target.mevr-incoming-$incomingKey"
if (Test-Path -LiteralPath $incoming) { throw 'Temporary DLL destination already exists; recovery is required.' }
try {
    if ($env:MEVR_TEST_ATOMIC_BARRIER) {
        $testRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')+'\'
        foreach ($p in $Game,$Dll,$env:MEVR_TEST_ATOMIC_BARRIER) { if (-not [IO.Path]::GetFullPath($p).StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase)) { throw 'Atomic test paths must be isolated.' } }
        $bytes=[IO.File]::ReadAllBytes($Dll); [IO.File]::WriteAllBytes($incoming,$bytes[0..([Math]::Max(0,[int]($bytes.Length/2)-1))])
        [IO.File]::WriteAllText($env:MEVR_TEST_ATOMIC_BARRIER,'ready')
        $deadline=[DateTime]::UtcNow.AddSeconds(15)
        while (-not (Test-Path -LiteralPath "$env:MEVR_TEST_ATOMIC_BARRIER.continue") -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
        if (-not (Test-Path -LiteralPath "$env:MEVR_TEST_ATOMIC_BARRIER.continue")) { throw 'Atomic test barrier timed out.' }
    }
    Copy-Item -LiteralPath $Dll -Destination $incoming -Force
    if ((Get-Sha $incoming) -ne $new) { throw 'Staged DLL hash mismatch.' }
    if (Test-Path -LiteralPath $target -PathType Leaf) {
        if (-not $cur -or (Get-Sha $target) -ne $cur) { throw 'The game DLL changed while installing; retry after resolving the conflict.' }
        $replace=[IO.File].GetMethod('Replace',[type[]]@([string],[string],[string]))
        $null=$replace.Invoke($null,@([string]$incoming,[string]$target,$null))
    } else { if ($cur) { throw 'The game DLL disappeared while installing; retry.' }; [IO.File]::Move($incoming,$target) }
} finally { if (Test-Path -LiteralPath $incoming) { Remove-Item -LiteralPath $incoming -Force } }
[IO.File]::WriteAllText($marker, $new)
# Steam build of MirrorsEdge.exe restarts itself through Steam (steam.exe -applaunch) when started directly; the restarted game has no MEVR_* environment and runs flat.
# steam_appid.txt beside the exe stops that restart. Created only for a Steam install and only if absent; removed on uninstall.
$appId = Join-Path $bin 'steam_appid.txt'; $appIdMark = "$appId.mevr-created"
if ($Game -like '*\steamapps\*' -and -not (Test-Path -LiteralPath $appId)) { [IO.File]::WriteAllText($appId, '17410'); [IO.File]::WriteAllText($appIdMark, 'created by Mirror''s Edge VR'); Write-Host 'steam_appid.txt created (keeps the Steam copy of the game from restarting itself without VR).' }
Write-Host "Installed $target ($((Get-Item -LiteralPath $target).Length) bytes)"

if (-not $KeepGameSettings) {
    if (-not (Test-Path -LiteralPath $ConfigDir -PathType Container)) {
        Write-Warning ("Game settings folder not found: $ConfigDir`n" +
            "Start Mirror's Edge once without VR to create it, then run the installer again to apply the VR settings (72 fps cap, no motion blur and speed streaks).")
    } else {
        # Потолок кадров UE3 (MaxSmoothedFrameRate=62) ниже 72 Гц шлема -> 72; размытие движения выключаем.
        if (Test-Path -LiteralPath $ini) {
            if (-not (Test-Path -LiteralPath "$ini.mevr-backup")) { Copy-Item -LiteralPath $ini -Destination "$ini.mevr-backup" }
            $t = Read-KeepText $ini
            $txt = $t.Text -replace '(?m)^MaxSmoothedFrameRate=\d+', 'MaxSmoothedFrameRate=72' -replace '(?m)^TdMotionBlur=True', 'TdMotionBlur=False'
            if ($txt -cne $t.Text) { Write-KeepText $ini $t $txt }
            Write-Host 'TdEngine.ini: MaxSmoothedFrameRate=72, TdMotionBlur=False (backup: TdEngine.ini.mevr-backup)'
        } else {
            Write-Warning "TdEngine.ini not found in $ConfigDir; the frame cap and motion blur were left as they are."
        }
        # Полосы скорости и эффект неуправляемого падения в VR неприятны.
        $hudText = "[TdGame.TdHudEffectManager]`r`nbEnableStreakEffect=False`r`nbEnableUncontrolledFallingEffect=False`r`n"
        if (Test-Path -LiteralPath $hud) {
            if (-not (Test-Path -LiteralPath "$hud.mevr-backup")) { Copy-Item -LiteralPath $hud -Destination "$hud.mevr-backup" }
            $hi = Read-KeepText $hud
        } else {
            if (-not (Test-Path -LiteralPath "$hud.mevr-backup") -and -not (Test-Path -LiteralPath "$hud.mevr-created")) {
                [IO.File]::WriteAllText("$hud.mevr-created", "TdHudEffects.ini was created by Mirror's Edge VR; uninstall removes it.")
            }
            $hi = @{ Enc = [Text.Encoding]::GetEncoding(28591); Bom = [byte[]]@() }
        }
        Write-KeepText $hud $hi $hudText
        Write-Host 'TdHudEffects.ini: speed streaks and falling effect off'
    }
}

# VR-тексты подсказок обучения (TdGameUI.int, секция TdTutorialMessages); идемпотентно, бэкап .mevr-backup
if ((Test-Path -LiteralPath $tutorialTool) -and (Test-Path -LiteralPath $intFile)) {
    . $tutorialTool
    $tutorialPaths=Get-VrTutorialPaths $Game
    $currentHash=Get-Sha $tutorialPaths.Int
    $tutorialIncoming="$($tutorialPaths.Int).mevr-incoming-$incomingKey"
    $backupIncoming="$($tutorialPaths.Bak).mevr-incoming-$incomingKey"
    try {
        if (-not (Test-Path -LiteralPath $tutorialPaths.Bak -PathType Leaf)) {
            if (Test-Path -LiteralPath $backupIncoming) { throw 'Tutorial backup staging file already exists.' }
            Copy-Item -LiteralPath $tutorialPaths.Int -Destination $backupIncoming
            if ((Get-Sha $backupIncoming) -ne $currentHash) { throw 'Tutorial backup changed while staging.' }
            [IO.File]::Move($backupIncoming,$tutorialPaths.Bak)
        }
        $original=Read-VrTutText $tutorialPaths.Int
        $final=Convert-VrMenuCallouts (Convert-VrTutorialText $original.Text)
        $current=Read-VrTutText $tutorialPaths.Int
        if ($current.Text -cne $final) {
            if (Test-Path -LiteralPath $tutorialIncoming) { throw 'Tutorial staging file already exists.' }
            [IO.File]::WriteAllBytes($tutorialIncoming,(ConvertTo-VrTutBytes $final $original.Kind))
            if ($env:MEVR_TEST_TUTORIAL_BARRIER) {
                $testRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')+'\'
                foreach ($p in $Game,$Dll,$env:MEVR_TEST_TUTORIAL_BARRIER) { if (-not [IO.Path]::GetFullPath($p).StartsWith($testRoot,[StringComparison]::OrdinalIgnoreCase)) { throw 'Tutorial test paths must be isolated.' } }
                [IO.File]::WriteAllText($env:MEVR_TEST_TUTORIAL_BARRIER,'ready'); Start-Sleep -Seconds 30
            }
            if ((Get-Sha $tutorialPaths.Int) -ne $currentHash) { throw 'Tutorial text changed while installing; retry.' }
            $replace=[IO.File].GetMethod('Replace',[type[]]@([string],[string],[string]))
            $null=$replace.Invoke($null,@([string]$tutorialIncoming,[string]$tutorialPaths.Int,$null))
        }
        Write-Host 'VR tutorial hints applied.'
    } finally {
        foreach ($tempFile in $tutorialIncoming,$backupIncoming) { if (Test-Path -LiteralPath $tempFile) { Remove-Item -LiteralPath $tempFile -Force } }
    }
}
