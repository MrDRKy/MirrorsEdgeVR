# Тест в шлеме: хост (с vpad) + игра. -Seconds 0 (по умолчанию) — без ограничения: идёт, пока пользователь сам не закроет игру; иначе по истечении -Seconds всё закрывается. Запуск: powershell -ExecutionPolicy Bypass -File tools\headset_test.ps1 [-Seconds 300]
param([int]$Seconds = 0, [switch]$Puppet, [switch]$Hook, [switch]$NoFallDamage, [switch]$WideFov, [switch]$Skate, [switch]$Spectator, [switch]$PhaseLock, [switch]$NoSpin, [string]$HostExe = '', [string]$Game = '')
# -HostExe — явная пара сборки (run_me_vr.bat <имя>): путь к mevr_host.exe; пусто — стандартный build\host\mevr_host.exe как раньше.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
# Game folder: -Game, else saved by the installer (%LOCALAPPDATA%\MeVR\game_path.txt), else C:\Games\Mirrors Edge, else the only one found (tools\Find-MirrorsEdge.ps1).
if (-not $Game) { . (Join-Path $PSScriptRoot 'Find-MirrorsEdge.ps1'); $Game = Resolve-MirrorsEdgeDefault }
$data = Join-Path $env:LOCALAPPDATA 'MeVR'
if (@(Get-Process -Name MirrorsEdge, mevr_host -ErrorAction SilentlyContinue).Count -gt 0) {
    throw 'Mirror Edge or VR host already running: закройте существующую сессию перед запуском.'
}
if ($Skate -and $Puppet) { throw 'Skate несовместим с Puppet.' }
# Temporary launch-time substitution of Mirror's Edge graphics settings (30.11.2026): the user's own TdEngine.ini
# (texture LODBias=1/4096, shadow bias 0, MSAA 2, foliage 0.5, no bicubic) coincided with flat black hands in game.
# Apply-MeSettings backs the ini up, writes the known-good values and, only when the ini looks reset (windowed or below 1920 wide),
# puts the game on the primary monitor's native size. Restore-MeSettings puts the user's file back after the game closes.
# Disable with MEVR_KEEP_SETTINGS=1.
$script:MeIniPath = $null; $script:MeIniBackup = $null
function Apply-MeSettings {
    if ($env:MEVR_KEEP_SETTINGS) { Write-Host 'game settings: left as they are (MEVR_KEEP_SETTINGS)'; return }
    $ini = Join-Path ([Environment]::GetFolderPath('MyDocuments')) "EA Games\Mirror's Edge\TdGame\Config\TdEngine.ini"
    if (-not (Test-Path -LiteralPath $ini)) {
        # No file: the game falls back to defaults with motion blur on. Create a minimal one for this run only.
        try {
            New-Item -ItemType Directory -Force -Path (Split-Path $ini) | Out-Null
            [IO.File]::WriteAllText($ini, "[SystemSettings]`r`nMotionBlur=false`r`nTdMotionBlur=False`r`n", [Text.Encoding]::ASCII)
            $script:MeIniPath = $ini; $script:MeIniCreated = $true
            Write-Host 'game settings: TdEngine.ini was missing, created a temporary one without motion blur (removed on exit)'
        } catch { Write-Warning "game settings: could not create TdEngine.ini: $($_.Exception.Message)" }
        return
    }
    $bytes = [IO.File]::ReadAllBytes($ini); $text = [Text.Encoding]::GetEncoding(28591).GetString($bytes)
    $bak = "$ini.mevr-user-settings"
    [IO.File]::WriteAllBytes($bak, $bytes)
    $set = [ordered]@{
        'ShadowFilterQualityBias' = '1'; 'MaxMultisamples' = '4'; 'FoliageDrawRadiusMultiplier' = '1.000000'; 'TdBicubicFiltering' = 'True'; 'MaxSmoothedFrameRate' = '72'
        'TEXTUREGROUP_World' = '(MinLODSize=256,MaxLODSize=1024,LODBias=0)'; 'TEXTUREGROUP_WorldNormalMap' = '(MinLODSize=512,MaxLODSize=1024,LODBias=0)'
        'TEXTUREGROUP_WorldSpecular' = '(MinLODSize=256,MaxLODSize=1024,LODBias=0)'; 'TEXTUREGROUP_Character' = '(MinLODSize=512,MaxLODSize=1024,LODBias=0)'
        'TEXTUREGROUP_CharacterNormalMap' = '(MinLODSize=512,MaxLODSize=1024,LODBias=0)'; 'TEXTUREGROUP_CharacterSpecular' = '(MinLODSize=512,MaxLODSize=1024,LODBias=0)'
        'TEXTUREGROUP_Weapon' = '(MinLODSize=512,MaxLODSize=1024,LODBias=0)'; 'TEXTUREGROUP_WeaponNormalMap' = '(MinLODSize=1024,MaxLODSize=1024,LODBias=0)'
        'TEXTUREGROUP_WeaponSpecular' = '(MinLODSize=512,MaxLODSize=1024,LODBias=0)'; 'TEXTUREGROUP_Vehicle' = '(MinLODSize=1024,MaxLODSize=2048,LODBias=0)'
        'TEXTUREGROUP_VehicleNormalMap' = '(MinLODSize=1024,MaxLODSize=2048,LODBias=0)'; 'TEXTUREGROUP_VehicleSpecular' = '(MinLODSize=1024,MaxLODSize=2048,LODBias=0)'
        'TEXTUREGROUP_Effects' = '(MinLODSize=256,MaxLODSize=1024,LODBias=0)'; 'TEXTUREGROUP_Skybox' = '(MinLODSize=512,MaxLODSize=2048,LODBias=0)'
        'TEXTUREGROUP_UI' = '(MinLODSize=1024,MaxLODSize=4096,LODBias=0)'; 'TEXTUREGROUP_LightAndShadowMap' = '(MinLODSize=512,MaxLODSize=4096,LODBias=0)'
    }
    $resX = [regex]::Match($text, '(?m)^ResX=(\d+)').Groups[1].Value; $full = [regex]::Match($text, '(?m)^Fullscreen=(\w+)').Groups[1].Value
    if (-not $resX -or [int]$resX -lt 1920 -or $full -ne 'True') {
        Add-Type -AssemblyName System.Windows.Forms
        $b = [Windows.Forms.Screen]::PrimaryScreen.Bounds
        $set['ResX'] = "$($b.Width)"; $set['ResY'] = "$($b.Height)"; $set['Fullscreen'] = 'True'
        Write-Host "game settings: resolution looked reset, using the primary monitor $($b.Width)x$($b.Height) fullscreen"
    }
    $n = 0
    foreach ($k in $set.Keys) {
        $re = [regex]('(?m)^' + [regex]::Escape($k) + '=[^\r\n]*')
        if ($re.IsMatch($text)) { $text = $re.Replace($text, { param($m) "$k=$($set[$k])" }, 1); $n++ }
    }
    # A missing key falls back to the game's compatibility defaults, which can
    # enable TdMotionBlur. Touch only SystemSettings, including duplicate keys.
    $eol = if ($text.Contains("`r`n")) { "`r`n" } else { "`n" }
    $sections = [regex]::Matches($text, '(?ims)^\[SystemSettings\][ \t]*\r?\n(?<body>.*?)(?=^\[|\z)')
    if ($sections.Count -eq 0) {
        if ($text.Length -and -not $text.EndsWith("`n")) { $text += $eol }
        $text += "[SystemSettings]${eol}MotionBlur=false${eol}TdMotionBlur=False${eol}"
        $n += 2
    } else {
        for ($i=$sections.Count-1; $i -ge 0; --$i) {
            $body=$sections[$i].Groups['body']; $value=$body.Value
            foreach ($pair in @(@('MotionBlur','false'),@('TdMotionBlur','False'))) {
                $re=[regex]('(?im)^[ \t]*'+[regex]::Escape($pair[0])+'[ \t]*=[^\r\n]*')
                if ($re.IsMatch($value)) { $value=$re.Replace($value,($pair[0]+'='+$pair[1])) }
                else { if ($value.Length -and -not $value.EndsWith("`n")) { $value += $eol }; $value += ($pair[0]+'='+$pair[1]+$eol) }
                $n++
            }
            $text=$text.Substring(0,$body.Index)+$value+$text.Substring($body.Index+$body.Length)
        }
    }
    # The game stores in [IniVersion] the timestamps of its own BaseEngine.ini and DefaultEngine.ini. When they do not
    # match this install (Steam verify/update, ini from another copy) it rebuilds the whole file from defaults at start:
    # motion blur and low resolution come back and every setting above is lost. Make the values match this install.
    if ($Game) {
        $stamps = @()
        foreach ($rel in @('Engine\Config\BaseEngine.ini', 'TdGame\Config\DefaultEngine.ini')) {
            $f = Join-Path $Game $rel
            if (Test-Path -LiteralPath $f -PathType Leaf) { $stamps += ([DateTimeOffset](Get-Item -LiteralPath $f).LastWriteTimeUtc).ToUnixTimeSeconds() }
        }
        if ($stamps.Count -eq 2) {
            $want = "0=$($stamps[0]).000000${eol}1=$($stamps[1]).000000${eol}"
            $ver = [regex]::Match($text, '(?ims)^\[IniVersion\][ \t]*\r?\n(?<body>.*?)(?=^\[|\z)')
            if ($ver.Success) {
                $body = $ver.Groups['body']; $rest = [regex]::Replace($body.Value, '(?im)^[ \t]*[01][ \t]*=[^\r\n]*\r?\n?', '')
                $text = $text.Substring(0, $body.Index) + $want + $rest + $text.Substring($body.Index + $body.Length)
            } else {
                if ($text.Length -and -not $text.EndsWith("`n")) { $text += $eol }
                $text += "[IniVersion]${eol}${want}"
            }
            $n++
        }
    }
    [IO.File]::WriteAllBytes($ini, [Text.Encoding]::GetEncoding(28591).GetBytes($text))
    $script:MeIniPath = $ini; $script:MeIniBackup = $bak
    Write-Host "game settings: $n known-good values applied for this run (your file is kept and put back on exit)"
}
function Restore-MeSettings {
    if ($script:MeIniCreated -and $script:MeIniPath -and (Test-Path -LiteralPath $script:MeIniPath)) {
        try { Remove-Item -LiteralPath $script:MeIniPath -Force; Write-Host 'game settings: temporary TdEngine.ini removed' } catch { Write-Warning "game settings: cleanup failed: $($_.Exception.Message)" }
        return
    }
    if ($script:MeIniBackup -and (Test-Path -LiteralPath $script:MeIniBackup)) {
        try { Copy-Item -LiteralPath $script:MeIniBackup -Destination $script:MeIniPath -Force; Write-Host 'game settings: your own file restored' } catch { Write-Warning "game settings: restore failed: $($_.Exception.Message)" }
    }
}
$h = $null; $g = $null; $cleanupIncomplete = $false
try {
# Тихий режим для запуска со спектатором (хост стартует ниже, поэтому переменная задаётся до него): без диагностических логов, camlog и записи session_*.csv
$recordMode = [bool]$env:MEVR_RECORD   # запись видео (run_me_vr_record.bat): тихий режим без спектатора и camlog
if ($Spectator -or $recordMode) { $env:MEVR_QUIET = '1' } else { Remove-Item Env:MEVR_QUIET -ErrorAction SilentlyContinue }
# архив логов прошлого прогона (не удаляем: по ним разбирается обратная связь), храним последние 8
$hist = Join-Path $data "history"; New-Item -ItemType Directory -Force $hist | Out-Null
$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
foreach ($f in "mevr.log", "mevr_host.log") { if (Test-Path "$data\$f") { Move-Item "$data\$f" "$hist\$($stamp)_$f" -Force } }
Get-ChildItem $hist -Filter "*_mevr.log" | Sort-Object Name -Descending | Select-Object -Skip 8 | Remove-Item -Force -ErrorAction SilentlyContinue
Get-ChildItem $hist -Filter "*_mevr_host.log" | Sort-Object Name -Descending | Select-Object -Skip 8 | Remove-Item -Force -ErrorAction SilentlyContinue
$hostExe = if ($HostExe) { $HostExe } else { "$root\build\host\mevr_host.exe" }
if (-not (Test-Path $hostExe)) { throw "нет VR-хоста: $hostExe" }
# Box hands are a development overlay. Do not let an old or edited host profile
# enable them in ordinary play, including when a pinned older host is retained.
if (-not $Skate -and $env:MEVR_ALLOW_TEST_HANDS -ne '1') { $env:MEVR_NOHANDS = '1' }
$h = Start-Process $hostExe -ArgumentList $(if ($Seconds -gt 0) { @('--vpad', '--seconds', ($Seconds + 30)) } else { @('--vpad') }) -WindowStyle Hidden -PassThru
# даём хосту открыть XR-сессию (лог хоста занят им, читать нельзя)
Start-Sleep 6
Write-Host "хост: $(if ($h.HasExited) { 'упал (Link/шлем не готовы?)' } else { 'работает' })"
if ($h.HasExited) { exit 2 }
$bin = Join-Path $Game 'Binaries'
Remove-Item Env:MEVR_STEREO -ErrorAction SilentlyContinue
if ($Puppet) { if ($recordMode) { Remove-Item Env:MEVR_CAMLOG -ErrorAction SilentlyContinue } else { $env:MEVR_CAMLOG = '1' }; $env:MEVR_PUPPET = '1'; Write-Host 'режим: марионетка (Traversal ведёт тело)' } else { Remove-Item Env:MEVR_PUPPET -ErrorAction SilentlyContinue }
if ($PhaseLock) { $env:MEVR_PHASELOCK = '1'; Write-Host 'фпс: Present ведомый такта XR (MEVR_PHASELOCK=1, спека ME_FPS_PHASELOCK)' } else { Remove-Item Env:MEVR_PHASELOCK -ErrorAction SilentlyContinue }
if ($NoSpin) { $env:MEVR_NOSPIN = '1'; Write-Host 'фпс: публикация без спин-ожидания ГПУ (MEVR_NOSPIN=1; проверять кадр глазами на рваность)' } else { Remove-Item Env:MEVR_NOSPIN -ErrorAction SilentlyContinue }
if ($Skate) { $env:MEVR_SKATE = '1'; Write-Host 'режим: скейт (MEVR_SKATE=1): стик вперёд — газ, доска из-за спины' } else { Remove-Item Env:MEVR_SKATE -ErrorAction SilentlyContinue }
if ($Hook) { $env:MEVR_HOOK = '1'; Write-Host 'хук в любую поверхность: триггер контроллера (Traversal, дальность по умолчанию)' } else { Remove-Item Env:MEVR_HOOK -ErrorAction SilentlyContinue }
if ($WideFov) { $env:MEVR_FOV = '140'; Write-Host 'FOV отсечения игры расширен до 140 (края/декали; небо и дымка по глазам исправлены 17.10)' } else { Remove-Item Env:MEVR_FOV -ErrorAction SilentlyContinue }
if ($NoFallDamage) { $env:MEVR_NOFALLDMG = '1' } else { Remove-Item Env:MEVR_NOFALLDMG -ErrorAction SilentlyContinue }
# Спектатор-камера (раз в N кадров вместо глаз, docs/specs/ME_SPECTATOR_FRAME_2026_10_25.md): -Spectator создаёт флаг spectator.on, без него флаг убирается. Кадр и ini не меняются. N = MEVR_SPEC_EVERY (по умолчанию 4).
$specFlag = Join-Path $data 'spectator.on'
if ($Spectator) { New-Item -ItemType Directory -Force $data | Out-Null; Set-Content $specFlag '1' -Encoding ASCII; if (-not $env:MEVR_SPEC_EVERY) { $env:MEVR_SPEC_EVERY = '4' }; $env:MEVR_QUIET = '1'; Remove-Item Env:MEVR_CAMLOG -ErrorAction SilentlyContinue; Write-Host "спектатор-камера: ВКЛ (кадр спектатора каждый $($env:MEVR_SPEC_EVERY)-й); тихий режим: диагностические логи, camlog и запись сессии выключены" } else { Remove-Item $specFlag -Force -ErrorAction SilentlyContinue; Remove-Item Env:MEVR_SPEC_EVERY -ErrorAction SilentlyContinue; Remove-Item Env:MEVR_QUIET -ErrorAction SilentlyContinue; Write-Host 'спектатор-камера: выкл' }
if (@(Get-Process -Name MirrorsEdge, mevr_host -ErrorAction SilentlyContinue | Where-Object { $_.Id -ne $h.Id }).Count -gt 0) { throw 'Mirror Edge or another VR host already running: запуск отменён.' }
Apply-MeSettings
$g = Start-Process "$bin\MirrorsEdge.exe" -WorkingDirectory $bin -PassThru
Write-Host "игра запущена, тест $(if ($Seconds -gt 0) { "$Seconds с" } else { 'без ограничения: закройте игру сами' })"
if ($Seconds -gt 0) { Start-Sleep $Seconds; Write-Host 'время вышло: закрываю игру и хост' } else { $g.WaitForExit(); Write-Host 'игра закрыта: останавливаю хост' }
} finally {
    if (Get-Command Restore-MeSettings -ErrorAction SilentlyContinue) { Start-Sleep 2; Restore-MeSettings }
    foreach ($owned in @($g, $h)) {
        if ($null -ne $owned) {
            try { if (-not $owned.HasExited) { $owned.Kill(); $null = $owned.WaitForExit(5000); if (-not $owned.HasExited) { $cleanupIncomplete = $true; Write-Warning 'Собственный процесс не завершился за 5 секунд после остановки.' } } }
            catch { $cleanupIncomplete = $true; Write-Warning ("Не удалось остановить собственный процесс: " + $_.Exception.Message) }
        }
    }
}
if ($cleanupIncomplete) { throw 'Не удалось завершить собственные процессы теста.' }
Write-Host 'готово: шлем можно снять'
