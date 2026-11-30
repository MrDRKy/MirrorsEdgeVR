# Locating Mirror's Edge (2008) and its files. Dot-source for the functions, or run:
#   Find-MirrorsEdge.ps1            - list found game folders with their source
#   Find-MirrorsEdge.ps1 -Resolve   - print one folder for developer scripts (saved -> C:\Games\Mirrors Edge -> single found), exit 1 if none/ambiguous
# Only reads the registry and files. Catalyst is excluded.
param([switch]$Resolve)

$script:MeLegacyDefault = 'C:\Games\Mirrors Edge'

function Get-MirrorsEdgeSavedPathFile { Join-Path $env:LOCALAPPDATA 'MeVR\game_path.txt' }

function Test-MirrorsEdgeDir([string]$Path) {
    if (-not $Path) { return $false }
    try { return [bool](Test-Path -LiteralPath (Join-Path $Path 'Binaries\MirrorsEdge.exe') -PathType Leaf) } catch { return $false }
}

function Get-MirrorsEdgeSavedPath {
    $f = Get-MirrorsEdgeSavedPathFile
    if (-not (Test-Path -LiteralPath $f -PathType Leaf)) { return $null }
    $p = ([IO.File]::ReadAllText($f)).Trim()
    if (Test-MirrorsEdgeDir $p) { return $p }
    return $null
}

function Save-MirrorsEdgePath([string]$Path) {
    $f = Get-MirrorsEdgeSavedPathFile
    New-Item -ItemType Directory -Force -Path (Split-Path $f) | Out-Null
    [IO.File]::WriteAllText($f, $Path, [Text.UTF8Encoding]::new($false))
}

function Get-MeRegValue([string]$Key, [string]$Name) {
    try { $v = (Get-ItemProperty -LiteralPath $Key -Name $Name -ErrorAction Stop).$Name; if ($v) { return [string]$v } } catch {}
    return $null
}

function Get-SteamLibraries {
    $roots = @(
        (Get-MeRegValue 'HKCU:\Software\Valve\Steam' 'SteamPath'),
        (Get-MeRegValue 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam' 'InstallPath'),
        (Get-MeRegValue 'HKLM:\SOFTWARE\Valve\Steam' 'InstallPath')
    ) | Where-Object { $_ } | ForEach-Object { $_ -replace '/', '\' }
    $libs = [Collections.Generic.List[string]]::new()
    foreach ($r in $roots) {
        $libs.Add($r)
        $vdf = Join-Path $r 'steamapps\libraryfolders.vdf'
        if (-not (Test-Path -LiteralPath $vdf -PathType Leaf)) { continue }
        foreach ($line in [IO.File]::ReadAllLines($vdf)) {
            # new format: "path" "D:\\SteamLibrary"; old format: "1" "D:\\SteamLibrary"
            $m = [regex]::Match($line, '^\s*"(?:path|\d+)"\s+"([^"]+)"')
            if ($m.Success -and $m.Groups[1].Value -match '[\\/]') {
                $lib = ($m.Groups[1].Value -replace '\\\\', '\') -replace '/', '\'
                $libs.Add($lib)
            }
        }
    }
    $seen = @{}
    return @($libs | Where-Object { $k = $_.TrimEnd('\').ToLowerInvariant(); if ($seen.ContainsKey($k)) { $false } else { $seen[$k] = 1; $true } })
}

# Returns objects { Path; Source } for every folder with Binaries\MirrorsEdge.exe (duplicates merged, sources joined).
function Find-MirrorsEdge {
    $found = [ordered]@{}
    $add = {
        param([string]$Path, [string]$Source)
        if (-not $Path) { return }
        $p = $Path.Trim().Trim('"').TrimEnd('\')
        if ($p -match 'Catalyst') { return }
        if (-not (Test-MirrorsEdgeDir $p)) {
            # some records point at Binaries itself
            if ((Split-Path $p -Leaf) -eq 'Binaries' -and (Test-MirrorsEdgeDir (Split-Path $p))) { $p = Split-Path $p } else { return }
        }
        $full = [IO.Path]::GetFullPath($p)
        $k = $full.ToLowerInvariant()
        if ($found.Contains($k)) { if ($found[$k].Source -notmatch [regex]::Escape($Source)) { $found[$k].Source += ", $Source" } }
        else { $found[$k] = [pscustomobject]@{ Path = $full; Source = $Source } }
    }
    # (a) Steam, app 17410
    foreach ($lib in Get-SteamLibraries) {
        $acf = Join-Path $lib 'steamapps\appmanifest_17410.acf'
        if (Test-Path -LiteralPath $acf -PathType Leaf) {
            $m = [regex]::Match([IO.File]::ReadAllText($acf), '"installdir"\s+"([^"]+)"')
            if ($m.Success) { & $add (Join-Path $lib ('steamapps\common\' + $m.Groups[1].Value)) 'Steam' }
        }
        & $add (Join-Path $lib 'steamapps\common\mirrors edge') 'Steam'
    }
    # (b) EA / Origin
    foreach ($k in @("HKLM:\SOFTWARE\WOW6432Node\EA Games\Mirror's Edge", "HKLM:\SOFTWARE\EA Games\Mirror's Edge")) {
        & $add (Get-MeRegValue $k 'Install Dir') 'EA'
    }
    # (c) GOG
    foreach ($base in @('HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games', 'HKLM:\SOFTWARE\GOG.com\Games')) {
        foreach ($g in @(Get-ChildItem -LiteralPath $base -ErrorAction SilentlyContinue)) {
            $name = Get-MeRegValue $g.PSPath 'gameName'
            if ($name -like "*Mirror*s Edge*" -and $name -notmatch 'Catalyst') { & $add (Get-MeRegValue $g.PSPath 'path') 'GOG' }
        }
    }
    # (d) Uninstall records
    foreach ($base in @('HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall', 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall',
            'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall', 'HKCU:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall')) {
        foreach ($u in @(Get-ChildItem -LiteralPath $base -ErrorAction SilentlyContinue)) {
            $name = Get-MeRegValue $u.PSPath 'DisplayName'
            if ($name -like "*Mirror*s Edge*" -and $name -notmatch 'Catalyst') { & $add (Get-MeRegValue $u.PSPath 'InstallLocation') 'Uninstall record' }
        }
    }
    # (e) typical folders
    $pf86 = ${env:ProgramFiles(x86)}; $pf = $env:ProgramFiles
    foreach ($d in @("$pf86\Steam\steamapps\common\mirrors edge", "$pf86\GOG Galaxy\Games\Mirror's Edge", "$pf\EA Games\Mirrors Edge",
            "$pf86\EA Games\Mirrors Edge", "$pf86\Origin Games\Mirror's Edge", $script:MeLegacyDefault)) {
        & $add $d 'Folder'
    }
    return @($found.Values)
}

# EA app / Origin builds ship an encrypted exe (PCGamingWiki): warn, do not block.
function Test-MirrorsEdgeEaOnly([string]$Source) { return ($Source -match 'EA' -and $Source -notmatch 'Steam|GOG') }

# Developer scripts: no questions. Saved path -> legacy C:\Games\Mirrors Edge -> exactly one found folder.
function Resolve-MirrorsEdgeDefault {
    $saved = Get-MirrorsEdgeSavedPath
    if ($saved) { return $saved }
    if (Test-MirrorsEdgeDir $script:MeLegacyDefault) { return $script:MeLegacyDefault }
    $all = @(Find-MirrorsEdge)
    if ($all.Count -eq 1) { return $all[0].Path }
    if ($all.Count -eq 0) { throw "Mirror's Edge not found. Pass -Game <game folder>." }
    throw ("Several Mirror's Edge folders found, pass -Game <folder>:`n" + (($all | ForEach-Object { "  $($_.Path)  [$($_.Source)]" }) -join "`n"))
}

function Select-MirrorsEdgeFolderDialog {
    Add-Type -AssemblyName System.Windows.Forms
    while ($true) {
        $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
        $dlg.Description = "Select the Mirror's Edge game folder (the one that contains the Binaries folder)"
        $dlg.ShowNewFolderButton = $false
        if ($dlg.ShowDialog() -ne [System.Windows.Forms.DialogResult]::OK) { return $null }
        $p = $dlg.SelectedPath
        if ((Split-Path $p -Leaf) -eq 'Binaries' -and (Test-MirrorsEdgeDir (Split-Path $p))) { $p = Split-Path $p }
        if (Test-MirrorsEdgeDir $p) { return $p }
        [void][System.Windows.Forms.MessageBox]::Show("Binaries\MirrorsEdge.exe was not found in:`n$p`n`nPlease select the Mirror's Edge game folder.", "Mirror's Edge VR")
    }
}

# Player installer: found list -> one: use it; several: ask a number; none: folder dialog. Returns { Path; Source } or $null.
function Select-MirrorsEdgeInteractive {
    $all = @(Find-MirrorsEdge)
    if ($all.Count -eq 1) { Write-Host "Found Mirror's Edge: $($all[0].Path)  [$($all[0].Source)]"; return $all[0] }
    if ($all.Count -gt 1) {
        Write-Host "Several Mirror's Edge installations found:"
        for ($i = 0; $i -lt $all.Count; $i++) { Write-Host ("  {0}) {1}  [{2}]" -f ($i + 1), $all[$i].Path, $all[$i].Source) }
        Write-Host '  0) Browse for another folder'
        while ($true) {
            $a = Read-Host "Type a number (1-$($all.Count), or 0) and press Enter"
            $n = 0
            if ([int]::TryParse($a, [ref]$n) -and $n -ge 0 -and $n -le $all.Count) { break }
        }
        if ($n -gt 0) { return $all[$n - 1] }
    } else {
        Write-Host "Mirror's Edge was not found automatically. Please select the game folder."
    }
    $p = Select-MirrorsEdgeFolderDialog
    if ($p) { return [pscustomobject]@{ Path = $p; Source = 'Selected folder' } }
    return $null
}

# Profile config folder Documents\EA Games\Mirror's Edge\TdGame\Config. Documents may be moved (OneDrive), so the shell path is used;
# when USERPROFILE is overridden (tests), the overridden profile wins.
function Get-MirrorsEdgeConfigDir {
    $docs = [Environment]::GetFolderPath('MyDocuments')
    if ($env:USERPROFILE -and $env:USERPROFILE.TrimEnd('\') -ne [Environment]::GetFolderPath('UserProfile').TrimEnd('\')) {
        $docs = Join-Path $env:USERPROFILE 'Documents'
    }
    return Join-Path $docs "EA Games\Mirror's Edge\TdGame\Config"
}

if ($MyInvocation.InvocationName -ne '.') {
    if ($Resolve) {
        try { Write-Output (Resolve-MirrorsEdgeDefault); exit 0 } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 1 }
    }
    $all = @(Find-MirrorsEdge)
    if ($all.Count -eq 0) { Write-Host "Mirror's Edge not found." }
    $all | ForEach-Object { Write-Host "$($_.Path)  [$($_.Source)]" }
    $s = Get-MirrorsEdgeSavedPath; if ($s) { Write-Host "saved: $s" }
}
