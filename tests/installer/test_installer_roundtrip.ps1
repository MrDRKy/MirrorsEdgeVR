# Player installer round trip on a FAKE game in %TEMP%: Install-MirrorEdgeVR -> checks -> Launch -> Uninstall-MirrorEdgeVR -> byte compare.
# No Python: child processes get a PATH with only Windows folders. Real game, real Documents, registry and headset are not touched
# (USERPROFILE/LOCALAPPDATA point into the fixture; the test aborts if the config folder would resolve outside it).
# Run: powershell -NoProfile -ExecutionPolicy Bypass -File tests\installer\test_installer_roundtrip.ps1
param([string]$TutorialSource = '')
$ErrorActionPreference = 'Stop'
$mod = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$fixture = Join-Path ([IO.Path]::GetTempPath()) ('mevr installer ' + [guid]::NewGuid().ToString('N'))
$saved = @{ USERPROFILE = $env:USERPROFILE; LOCALAPPDATA = $env:LOCALAPPDATA; PATH = $env:PATH; MEVR_INSTALL_WITNESS = $env:MEVR_INSTALL_WITNESS }
$script:fail = 0
function Check($ok, [string]$msg) { if ($ok) { Write-Host "  ok   $msg" } else { Write-Host "  FAIL $msg"; $script:fail++ } }
function Bytes([string]$p) { [IO.File]::ReadAllBytes($p) }
function Same([byte[]]$a, [byte[]]$b) { if ($a.Length -ne $b.Length) { return $false }; for ($i = 0; $i -lt $a.Length; $i++) { if ($a[$i] -ne $b[$i]) { return $false } }; return $true }
function Leftovers([string[]]$dirs) { @($dirs | Where-Object { Test-Path -LiteralPath $_ } | ForEach-Object { Get-ChildItem -LiteralPath $_ -Recurse -File | Where-Object { $_.Name -match '\.mevr-' } }) }
# Runs a .cmd of the package through a wrapper with stdin = nul (pause returns at once, no prompts). Returns @{ Code; Text }.
function Run-Cmd([string]$cmdName, [string[]]$cmdArgs) {
    $wrap = Join-Path $fixture 'run.cmd'
    $line = '@call "' + (Join-Path $pkg $cmdName) + '" ' + (($cmdArgs | ForEach-Object { if ($_ -match '^-') { $_ } else { '"' + $_ + '"' } }) -join ' ') + ' < nul'
    [IO.File]::WriteAllText($wrap, "@echo off`r`n$line`r`n", [Text.Encoding]::ASCII)
    $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    $out = & cmd.exe /d /c "`"$wrap`"" 2>&1
    $code = $LASTEXITCODE; $ErrorActionPreference = $prev
    return @{ Code = $code; Text = (($out | ForEach-Object { "$_" }) -join "`n") }
}

$pkg = Join-Path $fixture 'Mirrors Edge VR package'
$desk = Join-Path $fixture 'Desktop'
try {
    # --- package (copies of the real scripts + fake pair) ---
    New-Item -ItemType Directory -Force "$pkg\tools", "$pkg\build\game", "$pkg\build\host", $desk | Out-Null
    foreach ($f in 'installed_vr.ps1', 'install.ps1', 'Install-MirrorEdgeVR.cmd', 'Launch-MirrorEdgeVR.cmd', 'Uninstall-MirrorEdgeVR.cmd') { Copy-Item -LiteralPath (Join-Path $mod $f) -Destination $pkg }
    foreach ($f in 'pair_check.ps1', 'Find-MirrorsEdge.ps1', 'VrTutorialText.ps1', 'Install-Requirements.ps1') { Copy-Item -LiteralPath (Join-Path $mod "tools\$f") -Destination "$pkg\tools" }
    [IO.File]::WriteAllText("$pkg\build\game\d3d9.dll", 'vr dll v1')
    [IO.File]::WriteAllText("$pkg\build\host\mevr_host.exe", 'vr host v1')
    [IO.File]::WriteAllText("$pkg\tools\headset_test.ps1", "param([switch]`$Puppet, [switch]`$WideFov, [string]`$HostExe, [string]`$Game)`r`nAdd-Content -LiteralPath `$env:MEVR_INSTALL_WITNESS -Value `"`$Game`"`r`n", [Text.UTF8Encoding]::new($true))

    # --- environment: fake profile, no Python on PATH ---
    $env:USERPROFILE = Join-Path $fixture 'Profile'
    $env:LOCALAPPDATA = Join-Path $fixture 'Local'
    $env:MEVR_INSTALL_WITNESS = Join-Path $fixture 'launch.txt'
    # python/python3/py on PATH are traps that leave a witness file: any call from the installer fails the test
    $trap = Join-Path $fixture 'python-trap'; $pyWitness = Join-Path $fixture 'python-called.txt'
    New-Item -ItemType Directory -Force $trap | Out-Null
    foreach ($n in 'python', 'python3', 'py') { [IO.File]::WriteAllText("$trap\$n.cmd", "@echo %* >> `"$pyWitness`"`r`n@exit /b 9`r`n", [Text.Encoding]::ASCII) }
    $env:PATH = "$trap;$env:WINDIR\System32;$env:WINDIR;$env:WINDIR\System32\WindowsPowerShell\v1.0"
    Check ((Get-Command python).Source -like "$trap*") 'python on the test PATH is the trap'
    $cfg = Join-Path $env:USERPROFILE "Documents\EA Games\Mirror's Edge\TdGame\Config"
    . (Join-Path $pkg 'tools\Find-MirrorsEdge.ps1')
    if ((Get-MirrorsEdgeConfigDir) -ne $cfg) { throw "SAFETY: config folder resolves to $(Get-MirrorsEdgeConfigDir), not the fixture; aborting." }

    # --- fake game A: foreign d3d9.dll, real TdGameUI.int copy, ANSI TdEngine.ini, UTF-16 TdHudEffects.ini ---
    $game = Join-Path $fixture "Games\Mirror's Edge (fake)"
    $bin = Join-Path $game 'Binaries'; $intDir = Join-Path $game 'TdGame\Localization\INT'
    New-Item -ItemType Directory -Force $bin, $intDir, $cfg | Out-Null
    [IO.File]::WriteAllBytes("$bin\MirrorsEdge.exe", [byte[]]@())
    [IO.File]::WriteAllText("$bin\d3d9.dll", 'foreign mod dll')
    if (-not $TutorialSource) {
        $t = 'C:\Games\Mirrors Edge\TdGame\Localization\INT'
        $TutorialSource = if (Test-Path -LiteralPath "$t\TdGameUI.int.mevr-backup") { "$t\TdGameUI.int.mevr-backup" } else { "$t\TdGameUI.int" }
    }
    if (Test-Path -LiteralPath $TutorialSource) { Copy-Item -LiteralPath $TutorialSource -Destination "$intDir\TdGameUI.int" }
    else { [IO.File]::WriteAllText("$intDir\TdGameUI.int", "[TdTutorialMessages]`r`nButtonTestJump=Press <StringAliasBindings:GBA_Jump> to jump`r`n", [Text.Encoding]::ASCII) }
    [IO.File]::WriteAllBytes("$cfg\TdEngine.ini", [byte[]](@([Text.Encoding]::ASCII.GetBytes("[Engine]`r`nMaxSmoothedFrameRate=62`r`nName=caf")) + @(0xE9) + @([Text.Encoding]::ASCII.GetBytes("`r`n[SystemSettings]`r`nTdMotionBlur=True`r`nResX=1920`r`n"))))
    [IO.File]::WriteAllBytes("$cfg\TdHudEffects.ini", [byte[]](@(0xFF, 0xFE) + [Text.Encoding]::Unicode.GetBytes("[TdGame.TdHudEffectManager]`r`nbEnableStreakEffect=True`r`n")))
    $orig = @{}
    foreach ($p in "$bin\d3d9.dll", "$intDir\TdGameUI.int", "$cfg\TdEngine.ini", "$cfg\TdHudEffects.ini") { $orig[$p] = Bytes $p }

    Write-Host 'install over a foreign d3d9.dll'
    $r = Run-Cmd 'Install-MirrorEdgeVR.cmd' @('-Game', $game, '-DesktopDirectory', $desk)
    Check ($r.Code -ne 0 -and $r.Text.Contains('ReplaceExistingDll')) 'refuses to replace an unknown d3d9.dll without -ReplaceExistingDll'
    Check (Same (Bytes "$bin\d3d9.dll") $orig["$bin\d3d9.dll"]) 'foreign d3d9.dll untouched'
    $r = Run-Cmd 'Install-MirrorEdgeVR.cmd' @('-Game', $game, '-DesktopDirectory', $desk, '-ReplaceExistingDll')
    Check ($r.Code -eq 0) "install exit 0 $(if ($r.Code) { $r.Text })"
    Check ([IO.File]::ReadAllText("$bin\d3d9.dll") -eq 'vr dll v1') 'our d3d9.dll installed'
    Check ((Test-Path "$bin\d3d9.dll.mevr-backup") -and (Same (Bytes "$bin\d3d9.dll.mevr-backup") $orig["$bin\d3d9.dll"])) 'foreign d3d9.dll backed up next to it'
    $eng = Bytes "$cfg\TdEngine.ini"; $engText = [Text.Encoding]::GetEncoding(28591).GetString($eng)
    Check ($engText.Contains("MaxSmoothedFrameRate=72`r`n") -and $engText.Contains("TdMotionBlur=False`r`n") -and $engText.Contains("caf$([char]0xE9)`r`n")) 'TdEngine.ini: 72 fps, no motion blur, other bytes and CRLF kept'
    Check (Same (Bytes "$cfg\TdEngine.ini.mevr-backup") $orig["$cfg\TdEngine.ini"]) 'TdEngine.ini backup'
    $hudB = Bytes "$cfg\TdHudEffects.ini"
    Check ($hudB[0] -eq 0xFF -and $hudB[1] -eq 0xFE -and [Text.Encoding]::Unicode.GetString($hudB, 2, $hudB.Length - 2).Contains('bEnableStreakEffect=False')) 'TdHudEffects.ini rewritten in its UTF-16 encoding'
    Check (Same (Bytes "$cfg\TdHudEffects.ini.mevr-backup") $orig["$cfg\TdHudEffects.ini"]) 'TdHudEffects.ini backup'
    Check ([IO.File]::ReadAllText("$intDir\TdGameUI.int").Contains('; MEVR-VR-TUTORIAL-TEXT')) 'VR tutorial texts applied (PowerShell, no Python)'
    Check (Test-Path -LiteralPath (Join-Path $desk "Mirror's Edge VR.lnk")) 'desktop shortcut'
    Check (([IO.File]::ReadAllText("$env:LOCALAPPDATA\MeVR\game_path.txt")) -eq $game) 'game path saved for the launcher'

    Write-Host 'reinstall and launch'
    $r = Run-Cmd 'Install-MirrorEdgeVR.cmd' @('-DesktopDirectory', $desk)
    Check ($r.Code -eq 0 -and $r.Text.Contains('previous install')) "reinstall without -Game reuses the saved folder $(if ($r.Code) { $r.Text })"
    $r = Run-Cmd 'Launch-MirrorEdgeVR.cmd' @()
    Check ($r.Code -eq 0 -and (Test-Path $env:MEVR_INSTALL_WITNESS) -and (Get-Content -LiteralPath $env:MEVR_INSTALL_WITNESS -Raw).Trim() -eq $game) "launch passes the installed game folder $(if ($r.Code) { $r.Text })"

    Write-Host 'uninstall refuses a d3d9.dll that is not ours'
    [IO.File]::WriteAllText("$bin\d3d9.dll", 'mod installed later by the player')
    $r = Run-Cmd 'Uninstall-MirrorEdgeVR.cmd' @('-DesktopDirectory', $desk)
    Check ($r.Code -ne 0 -and (Test-Path "$cfg\TdEngine.ini.mevr-backup") -and (Test-Path "$bin\d3d9.dll.mevr-backup")) 'refused, nothing changed'
    [IO.File]::WriteAllText("$bin\d3d9.dll", 'vr dll v1')

    Write-Host 'uninstall'
    $r = Run-Cmd 'Uninstall-MirrorEdgeVR.cmd' @('-DesktopDirectory', $desk)
    Check ($r.Code -eq 0) "uninstall exit 0 $(if ($r.Code) { $r.Text })"
    foreach ($p in $orig.Keys) { Check ((Test-Path -LiteralPath $p) -and (Same (Bytes $p) $orig[$p])) "byte-equal to original: $(Split-Path $p -Leaf)" }
    Check ((Leftovers @($game, $cfg)).Count -eq 0) 'no .mevr-* files left in game and config folders'
    Check (-not (Test-Path -LiteralPath (Join-Path $desk "Mirror's Edge VR.lnk"))) 'shortcut removed'
    Check (-not (Test-Path "$env:LOCALAPPDATA\MeVR\game_path.txt")) 'saved game path removed'
    Check ((Test-Path "$pkg\build\installed-vr") -and -not (Test-Path "$pkg\build\installed-vr\state.json")) 'saved VR files kept (no question asked without a console), install record removed'

    # --- fake game B: no d3d9.dll, no TdHudEffects.ini, explicit -ConfigDir; then a missing config folder ---
    Write-Host 'clean game, -ConfigDir, no TdHudEffects.ini'
    $gameB = Join-Path $fixture 'Games\B'; $cfgB = Join-Path $fixture 'Other Docs\Config'
    New-Item -ItemType Directory -Force "$gameB\Binaries", $cfgB | Out-Null
    [IO.File]::WriteAllBytes("$gameB\Binaries\MirrorsEdge.exe", [byte[]]@())
    [IO.File]::WriteAllText("$cfgB\TdEngine.ini", "MaxSmoothedFrameRate=62`nTdMotionBlur=True`n")
    $engB = Bytes "$cfgB\TdEngine.ini"
    $r = Run-Cmd 'Install-MirrorEdgeVR.cmd' @('-Game', $gameB, '-DesktopDirectory', $desk, '-ConfigDir', $cfgB)
    Check ($r.Code -eq 0 -and (Test-Path "$cfgB\TdHudEffects.ini") -and (Test-Path "$cfgB\TdHudEffects.ini.mevr-created")) "install creates TdHudEffects.ini and remembers that $(if ($r.Code) { $r.Text })"
    Check ([IO.File]::ReadAllText("$cfgB\TdEngine.ini") -eq "MaxSmoothedFrameRate=72`nTdMotionBlur=False`n") 'LF line endings kept'
    $r = Run-Cmd 'Uninstall-MirrorEdgeVR.cmd' @('-DesktopDirectory', $desk, '-ConfigDir', $cfgB)
    Check ($r.Code -eq 0 -and -not (Test-Path "$gameB\Binaries\d3d9.dll") -and -not (Test-Path "$cfgB\TdHudEffects.ini") -and (Same (Bytes "$cfgB\TdEngine.ini") $engB)) "uninstall: d3d9.dll and created TdHudEffects.ini removed, TdEngine.ini original $(if ($r.Code) { $r.Text })"
    Check ((Leftovers @($gameB, $cfgB)).Count -eq 0) 'no .mevr-* files left'

    Write-Host 'missing config folder (game never started)'
    $missingCfg = Join-Path $fixture 'No Docs\Config'
    $r = Run-Cmd 'Install-MirrorEdgeVR.cmd' @('-Game', $gameB, '-DesktopDirectory', $desk, '-ConfigDir', $missingCfg)
    Check ($r.Code -eq 0 -and $r.Text.Contains('Game settings folder not found')) 'install reports the missing settings folder and still installs'
    $r = Run-Cmd 'Uninstall-MirrorEdgeVR.cmd' @('-DesktopDirectory', $desk, '-ConfigDir', $missingCfg)
    Check ($r.Code -eq 0 -and $r.Text.Contains('Game settings folder not found') -and -not (Test-Path "$gameB\Binaries\d3d9.dll")) 'uninstall reports it too and removes the DLL'

    Write-Host 'failed install rolls back'
    $intB = Join-Path $gameB 'TdGame\Localization\INT\TdGameUI.int'
    New-Item -ItemType Directory -Force (Split-Path $intB) | Out-Null
    [IO.File]::WriteAllText($intB, "[TdTutorialMessages]`r`nButtonTestJump=Press <StringAliasBindings:GBA_Jump>`r`n")
    (Get-Item -LiteralPath $intB).IsReadOnly = $true
    $r = Run-Cmd 'Install-MirrorEdgeVR.cmd' @('-Game', $gameB, '-DesktopDirectory', $desk, '-ConfigDir', $cfgB)
    (Get-Item -LiteralPath $intB).IsReadOnly = $false
    Check ($r.Code -ne 0 -and -not (Test-Path "$gameB\Binaries\d3d9.dll") -and -not (Test-Path "$gameB\Binaries\d3d9.dll.mevr-installed") -and
        -not (Test-Path "$intB.mevr-backup") -and (Same (Bytes "$cfgB\TdEngine.ini") $engB) -and -not (Test-Path "$cfgB\TdHudEffects.ini")) 'game and settings back to the state before the failed install'
    Check (-not (Test-Path -LiteralPath $pyWitness)) 'Python was never called'
} finally {
    foreach ($k in $saved.Keys) { Set-Item -Path "Env:$k" -Value $saved[$k] -ErrorAction SilentlyContinue }
    $full = [IO.Path]::GetFullPath($fixture); $tmp = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\') + '\'
    if ($full.StartsWith($tmp, [StringComparison]::OrdinalIgnoreCase) -and (Test-Path -LiteralPath $full)) {
        Get-ChildItem -LiteralPath $full -Recurse -File | ForEach-Object { $_.IsReadOnly = $false }
        Remove-Item -LiteralPath $full -Recurse -Force
    }
}
if ($script:fail) { Write-Host "installer round trip: FAIL ($script:fail)"; exit 1 }
Write-Host 'installer round trip: PASS'
exit 0
