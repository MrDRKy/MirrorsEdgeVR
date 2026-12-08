# VR tutorial hints for Mirror's Edge: replaces key names with VR gestures in TdGameUI.int (sections [TdTutorialMessages] and [TdSplashHints]; [TdPopUps] PopUp4 = cutscene skip hint).
# PowerShell port of tools/vr_tutorial_text.py (same texts and rules), so the player install path needs no Python.
#   powershell -ExecutionPolicy Bypass -File VrTutorialText.ps1 -Action apply|restore|check [-GameDir <game folder>]
# Dot-source (no -Action) to get the functions: Invoke-VrTutorialText, Get-VrTutorialPaths.
# Encoding: UTF-16 (BOM) and UTF-8 (BOM / no BOM) as in the Python version. A file without BOM that is not valid UTF-8
# (the stock INT file is Windows-1252: (c), (R), right quote) is kept byte-exact here; the Python version turns those bytes into U+FFFD.
param(
    [ValidateSet('apply', 'restore', 'check', '')][string]$Action = '',
    [string]$GameDir = ''
)

$script:VrTutMark = '; MEVR-VR-TUTORIAL-TEXT'
$script:VrTutSections = @('[TdTutorialMessages]', '[TdSplashHints]')   # tutorial hints and loading-screen hints

function New-VrTutMap([object[]]$Pairs) {
    $m = [System.Collections.Generic.Dictionary[string, string]]::new([StringComparer]::Ordinal)
    for ($i = 0; $i -lt $Pairs.Count; $i += 2) { $m[$Pairs[$i]] = $Pairs[$i + 1] }
    return , $m
}

$script:VrTutAlias = New-VrTutMap @(
    'GBA_Jump', 'Swing both arms up',
    'GBA_Crouch', 'Crouch down',
    'GBA_Fire', 'Pull the trigger',
    'GBA_StrafeLeft', 'Left stick',
    'GBA_StrafeRight', '',
    'GBA_Strafe', '',
    'GBA_MoveForward', '',
    'GBA_TurnLeft', 'Right stick',
    'GBA_TurnRight', '',
    'GBA_LookUp', '',
    'GBA_LookDown', '',
    'GBA_Look_Gamepad', '',
    'GBA_LookAt', 'Press B',
    'GBA_Use', 'Use your hand',
    'GBA_InGameMenu', 'Press X',
    'GBA_SwitchWeapon', 'Grab the weapon and pull',
    'GBA_ReactionTime', 'Press A',
    'GBA_LookBehind', 'Turn around'
)

$script:VrTutOverride = New-VrTutMap @(
    'ButtonTestJump', 'Swing both arms up for upwards movement such as jumping. Try to jump',
    'ButtonTestCrouch', 'Crouch down (physically) for downwards movement such as crouching. Try to crouch',
    'ButtonTestObj', 'Press X on the left controller to open the objectives screen, containing your training challenges. Open the objectives screen',
    'Slide', 'Crouch down (physically) while running to slide under the red vent',
    'LookAt', 'Press B (right controller) to show a red arrow pointing to your goal. Celeste is calling you over; get to her',
    'SpeedVault', 'Swing both arms up when close to low obstacles to speed vault. This move builds momentum',
    'Barge', 'Punch the red doors open with a fast thrust of your hand',
    'Balance', 'Lean your body and raise the hand on the side you are falling to keep your balance on the beam',
    'Swing', 'Swing both arms up to jump to the red crossbar, then hold the grip with a raised hand to grab it and start swinging',
    'SwingHint', 'Swing your body or arms to build momentum, then release the grip to fly to the red pipe ahead',
    'ClimbOne', 'Reach the pipe with a raised hand and hold the grip to climb. Look at the pipe to the left and Swing both arms up to jump',
    'ClimbTwo', 'Left stick toward the next pipe together with Swing both arms up jumps left or right between pipes',
    'Shimmy', 'Swing both arms up to run up the wall, then grab the ledge above with the grip',
    'PreShimmy', 'While hanging, move hand over hand to shimmy left or right. The fence here prevents you from getting up. Look around the corner to the left for a way up',
    'ClimbUp', 'Pull yourself up with your hands to get up',
    'VJumpGrab', 'Swing both arms up to run up the wall, turn around and swing again - the jump goes where you look. Wallrun, turn, jump is a very useful combination of moves',
    'JumpToGrab', 'Swing both arms up to run up the wall, then grab the rooftop edge with the grip',
    'LedgeWalk', 'Use the left stick to walk along the ledge. Carefully walk out on the ledge ahead',
    'ZipLine', 'Swing both arms up to jump to the zipline, then hold the grip with a raised hand to grab it',
    'SoftLanding', 'Release the grip and crouch down just before landing to dismount the zipline. Try to land on the soft red object below - it will break your fall',
    'CoilJump', 'Crouch down (physically) in the air to coil up and make yourself smaller. Jump (Swing both arms up) and coil over the barbed wire ahead',
    'RollLanding', 'Crouch down (physically) just before touching the ground after a high fall to skill roll. This will smoothen out the landing',
    'MeleeAttack', 'Punch with a fast thrust of your fist. This is your basic attack. Try to hit Celeste''s hands',
    'LowMeleeAttack', 'Crouch down (physically) and punch to do a low punch',
    'JumpKickAttack', 'Jump (Swing both arms up) at an enemy to jump kick - the kick is automatic. Damage from this attack depends on your momentum',
    'SlideKickAttack', 'Slide into an enemy (crouch down while running) to slide kick - the kick is automatic. Slide kicks are effective for ducking under hostile attacks and connecting with a powerful stun',
    'RearDisarm', 'Grab a hostile''s weapon from the back with the grip and pull it toward you to disarm',
    'DiscardWeapon', 'Release the grip to drop a weapon; grab one with the grip to pick it up. To fire, pull the trigger - but don''t hit Celeste! Drop the weapon',
    'FrontDisarm', 'When the weapon turns red, grab it with the grip and pull it toward you to disarm. Timing is very important',
    'Interact', 'Use your hand on objects: touch buttons, grab a valve and turn it like a wheel. Open the door',
    'Combo', 'Jump kick, then punch, punch with your fists to perform a powerful combination',
    'RTDisarm', 'Press A (right controller) to enter slow motion when Reaction Time is available (blue reticle). This makes it easy to disarm hostiles. Running generates Reaction Time',
    'SplashHint4', 'If you are stuck and need guidance - press B (right controller) to show a red arrow pointing in the right direction',
    'SplashHint6', 'Touch buttons with your hand to use them, like in this elevator. Grab valves and turn them by hand'
)

# Section [TdPopUps]: cutscene skip hint (TdSPHUD popup 5). The game draws it as <Back glyph> + PopUp4 with a pad,
# 'Press Space ' + PopUp4 without; the mod skips on any trigger held (core/cine_skip.hpp), so only the action text changes.
$script:VrTutPopUps = New-VrTutMap @(
    'PopUp4', 'or hold any trigger to skip'
)

# Returns @{ Text; Kind } where Kind is utf16le / utf16be / utf8bom / utf8 / bytes (no BOM, not UTF-8: byte-exact Latin-1 round trip).
function Read-VrTutText([string]$Path) {
    $b = [IO.File]::ReadAllBytes($Path)
    if ($b.Length -ge 2 -and $b[0] -eq 0xFF -and $b[1] -eq 0xFE) { return @{ Text = [Text.Encoding]::Unicode.GetString($b, 2, $b.Length - 2); Kind = 'utf16le' } }
    if ($b.Length -ge 2 -and $b[0] -eq 0xFE -and $b[1] -eq 0xFF) { return @{ Text = [Text.Encoding]::BigEndianUnicode.GetString($b, 2, $b.Length - 2); Kind = 'utf16be' } }
    if ($b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF) { return @{ Text = [Text.UTF8Encoding]::new($false).GetString($b, 3, $b.Length - 3); Kind = 'utf8bom' } }
    try { return @{ Text = [Text.UTF8Encoding]::new($false, $true).GetString($b); Kind = 'utf8' } }
    catch { return @{ Text = [Text.Encoding]::GetEncoding(28591).GetString($b); Kind = 'bytes' } }
}

function ConvertTo-VrTutBytes([string]$Text, [string]$Kind) {
    switch ($Kind) {
        # Python writes 'utf-16' as BOM + little-endian on Windows, also for a big-endian source
        { $_ -in 'utf16le', 'utf16be' } { return [byte[]](@(0xFF, 0xFE) + [Text.Encoding]::Unicode.GetBytes($Text)) }
        'utf8bom' { return [byte[]](@(0xEF, 0xBB, 0xBF) + [Text.UTF8Encoding]::new($false).GetBytes($Text)) }
        'utf8' { return [Text.UTF8Encoding]::new($false).GetBytes($Text) }
        default { return [Text.Encoding]::GetEncoding(28591).GetBytes($Text) }
    }
}

function Convert-VrTutorialText([string]$Text) {
    $nl = if ($Text.Contains("`r`n")) { "`r`n" } else { "`n" }
    $out = [System.Collections.Generic.List[string]]::new()
    $inSec = $false
    $inPop = $false
    $evaluator = [Text.RegularExpressions.MatchEvaluator] {
        param($m)
        $v = $null
        if ($script:VrTutAlias.TryGetValue($m.Groups[1].Value, [ref]$v)) { $v } else { '' }
    }
    foreach ($line in $Text.Split([string[]]@($nl), [StringSplitOptions]::None)) {
        $eq = $line.IndexOf('=')
        $key = if ($eq -ge 0) { $line.Substring(0, $eq) } else { $null }
        if ($line.StartsWith('[')) {
            $inSec = $script:VrTutSections -ccontains $line.Trim()
            $inPop = $line.Trim() -ceq '[TdPopUps]'
        } elseif ($inPop -and $eq -ge 0 -and $script:VrTutPopUps.ContainsKey($key)) {
            $line = $key + '=' + $script:VrTutPopUps[$key]
        } elseif ($inSec -and $eq -ge 0 -and $script:VrTutOverride.ContainsKey($key)) {
            $val = $line.Substring($eq + 1)
            $pre = [regex]::Match($val, '^(%[A-Za-z_]+%)*').Value   # SixAxis icons stay as they are
            $line = $key + '=' + $pre + $script:VrTutOverride[$key]
        } elseif ($inSec -and $eq -ge 0 -and $line.Contains('<StringAliasBindings:')) {
            $val = $line.Substring($eq + 1)
            $val = [regex]::Replace($val, '<StringAliasBindings:([A-Za-z_]+)>', $evaluator)
            $val = [regex]::Replace($val, '\s{2,}', ' ').Trim()
            $val = [regex]::Replace($val, '(Left stick|Right stick)( ?\1)+', '$1')
            $val = [regex]::Replace($val, '^(Left stick|Right stick)( \1)+', '$1')
            $line = $key + '=' + $val
        }
        $out.Add($line)
    }
    $res = [string]::Join($nl, $out)
    if (-not $res.Contains($script:VrTutMark)) { $res += $nl + $script:VrTutMark }
    return $res
}

function Convert-VrMenuCallouts([string]$Text) {
    $section = '(?ims)(^\[TdButtonCallouts\][^\r\n]*\r?\n)(.*?)(?=^\[|\z)'
    return [regex]::Replace($Text, $section, [Text.RegularExpressions.MatchEvaluator] {
        param($m)
        $body = [regex]::Replace($m.Groups[2].Value, '(?im)^(?![;#])([^\r\n=]+=)([^\r\n]*)', [Text.RegularExpressions.MatchEvaluator] {
            param($line)
            $line.Groups[1].Value + [regex]::Replace($line.Groups[2].Value, '(?i)<StringAliasMap:[^>\r\n]+>', '')
        })
        $m.Groups[1].Value + $body
    })
}

function Get-VrTutorialPaths([string]$GameDir) {
    $int = Join-Path $GameDir 'TdGame\Localization\INT\TdGameUI.int'
    return @{ Int = $int; Bak = "$int.mevr-backup" }
}

function Invoke-VrMenuCallouts([string]$GameDir) {
    $p = Get-VrTutorialPaths $GameDir
    if (-not (Test-Path -LiteralPath $p.Int -PathType Leaf)) { throw "file not found: $($p.Int)" }
    $cur = Read-VrTutText $p.Int
    $new = Convert-VrMenuCallouts $cur.Text
    if ($new -cne $cur.Text) { [IO.File]::WriteAllBytes($p.Int, (ConvertTo-VrTutBytes $new $cur.Kind)) }
}

# Returns @{ Code; Message }. Code 0 = ok, 1 = INT file missing, 2 = bad action.
function Invoke-VrTutorialText([string]$Action, [string]$GameDir) {
    $p = Get-VrTutorialPaths $GameDir
    if (-not (Test-Path -LiteralPath $p.Int -PathType Leaf)) { return @{ Code = 1; Message = "file not found: $($p.Int)" } }
    $cur = Read-VrTutText $p.Int
    switch ($Action) {
        'check' { return @{ Code = 0; Message = $(if ($cur.Text.Contains($script:VrTutMark)) { 'applied' } else { 'not applied' }) } }
        'restore' {
            if (Test-Path -LiteralPath $p.Bak -PathType Leaf) {
                [IO.File]::WriteAllBytes($p.Int, [IO.File]::ReadAllBytes($p.Bak))
                return @{ Code = 0; Message = 'restored from backup' }
            }
            return @{ Code = 0; Message = 'no backup' }
        }
        'apply' {
            if (-not (Test-Path -LiteralPath $p.Bak -PathType Leaf)) { [IO.File]::WriteAllBytes($p.Bak, [IO.File]::ReadAllBytes($p.Int)) }
            $orig = Read-VrTutText $p.Bak   # always from the original, so texts can be updated by a repeated apply
            $new = Convert-VrTutorialText $orig.Text
            if ($cur.Text -ceq $new) { return @{ Code = 0; Message = 'already applied' } }
            [IO.File]::WriteAllBytes($p.Int, (ConvertTo-VrTutBytes $new $orig.Kind))
            return @{ Code = 0; Message = "applied; backup: $($p.Bak)" }
        }
    }
    return @{ Code = 2; Message = 'usage: -Action apply|restore|check' }
}

if ($Action) {
    if (-not $GameDir) { $GameDir = if ($env:MEVR_GAME_DIR) { $env:MEVR_GAME_DIR } else { 'C:\Games\Mirrors Edge' } }
    $r = Invoke-VrTutorialText $Action $GameDir
    Write-Host $r.Message
    exit $r.Code
}
