param(
    [string]$SourceRoot = (Split-Path $PSScriptRoot -Parent),
    [string]$OutputDirectory = (Join-Path $PSScriptRoot '../../../publish/release'),
    [switch]$Rebuild
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'PublicReleaseGate.ps1')
$SourceRoot=[IO.Path]::GetFullPath($SourceRoot)
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if ($Rebuild) {
    & (Join-Path $SourceRoot 'build_game.ps1'); if ($LASTEXITCODE -ne 0) { throw 'Game DLL build failed.' }
    & (Join-Path $SourceRoot 'build_host.ps1'); if ($LASTEXITCODE -ne 0) { throw 'XR host build failed.' }
}
$version=[IO.File]::ReadAllText((Join-Path $SourceRoot 'VERSION')).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?$') { throw 'Invalid VERSION' }
$zipName="MirrorsEdgeVR-v$version.zip"
$zip=Join-Path $OutputDirectory $zipName
if ((Test-Path -LiteralPath $zip) -or (Test-Path -LiteralPath "$zip.sha256") -or (Test-Path -LiteralPath (Join-Path $OutputDirectory 'release.json'))) { throw 'Release output already exists; choose another output directory.' }
$files=[ordered]@{}
foreach ($f in 'MirrorsEdgeVR.exe','installed_vr.ps1','install.ps1','Install-MirrorEdgeVR.cmd','Launch-MirrorEdgeVR.cmd','Uninstall-MirrorEdgeVR.cmd','Update-MirrorEdgeVR.cmd','VERSION') { $files[$f]=$f }
foreach ($f in 'pair_check.ps1','Find-MirrorsEdge.ps1','VrTutorialText.ps1','headset_test.ps1','Update-MirrorEdgeVR.ps1','UpdateApply.ps1','UpdateZipSafety.ps1','UpdateTransaction.ps1','UpdateChild.ps1') { $files["tools\$f"]="tools\$f" }
foreach ($f in 'LICENSE','NOTICE','LICENSES.txt','README.txt') { $files[$f]=if (Test-Path -LiteralPath (Join-Path $SourceRoot "release\$f") -PathType Leaf) { "release\$f" } else { $f } }
$files['build\game\d3d9.dll']='build\game\d3d9.dll'; $files['build\host\mevr_host.exe']='build\host\mevr_host.exe'
$launcherBuilder=Join-Path $SourceRoot 'launcher-app\build_launcher.ps1'
foreach ($relative in $files.Keys) { if ($relative -eq 'MirrorsEdgeVR.exe' -and (Test-Path -LiteralPath $launcherBuilder -PathType Leaf)) { continue }; if (-not (Test-Path -LiteralPath (Join-Path $SourceRoot $files[$relative]) -PathType Leaf)) { throw "Missing release input: $relative" } }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$stage=Join-Path $OutputDirectory ('.stage-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
$package=Join-Path $stage 'package'; New-Item -ItemType Directory -Path $package | Out-Null
$tempZip=Join-Path $stage 'release.zip'
try {
    if (Test-Path -LiteralPath $launcherBuilder -PathType Leaf) { & $launcherBuilder -OutputDirectory (Join-Path $stage 'launcher') -EmbedRequirements }
    $backgroundApproved=$false
    $background=Join-Path $SourceRoot 'launcher-app\background.png'
    if (Test-Path -LiteralPath $background -PathType Leaf) { $backgroundApproved=(Get-FileHash -LiteralPath $background -Algorithm SHA256).Hash -eq 'ED53156B37ADA6FD59F893E86D2DA821C1E513633773467C29EE69D5F87A9F9F' }
    foreach ($relative in $files.Keys) {
        $source=if ($relative -eq 'MirrorsEdgeVR.exe' -and (Test-Path -LiteralPath $launcherBuilder -PathType Leaf)) { Join-Path $stage 'launcher\MirrorsEdgeVR.exe' } else { Join-Path $SourceRoot $files[$relative] }
        $dest=Join-Path $package $relative
        $null=New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent)
        Copy-Item -LiteralPath $source -Destination $dest
        if ($relative -eq 'installed_vr.ps1') {
            $helper=[IO.File]::ReadAllText((Join-Path $SourceRoot 'tools\Install-Requirements.ps1'))
            $script=[IO.File]::ReadAllText($dest)
            $script=$script.Replace(". (Join-Path `$PSScriptRoot 'tools\Install-Requirements.ps1')",$helper)
            [IO.File]::WriteAllText($dest,$script,[Text.UTF8Encoding]::new($true))
        }
        if ($relative -eq 'NOTICE') {
            $license=Join-Path $SourceRoot 'release\VIGEMBUS-LICENSE.txt'; if (-not (Test-Path -LiteralPath $license -PathType Leaf)) { $license=Join-Path $SourceRoot 'VIGEMBUS-LICENSE.txt' }
            [IO.File]::AppendAllText($dest,"`r`nViGEmBus 1.22.0: https://github.com/nefarius/ViGEmBus`r`n"+[IO.File]::ReadAllText($license))
        }
        $bytes=[IO.File]::ReadAllBytes($dest); $hash=(Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash
        if ($relative -eq 'MirrorsEdgeVR.exe' -and $backgroundApproved) {
            # Compressed pixels and signed provenance contain accidental regex
            # matches. Exclude only this exact reviewed embedded PNG, once.
            $latin=[Text.Encoding]::GetEncoding(28591)
            $haystack=$latin.GetString($bytes); $needle=$latin.GetString([IO.File]::ReadAllBytes($background))
            $offset=$haystack.IndexOf($needle,[StringComparison]::Ordinal)
            if ($offset -lt 0 -or $haystack.IndexOf($needle,$offset+1,[StringComparison]::Ordinal) -ge 0) { throw 'Launcher must contain exactly one reviewed background.' }
            [Array]::Clear($bytes,$offset,$needle.Length)
        }
        if ($relative -eq 'MirrorsEdgeVR.exe' -and (Test-Path -LiteralPath $launcherBuilder -PathType Leaf)) {
            $latin=[Text.Encoding]::GetEncoding(28591)
            foreach ($entry in @(@('vc_redist.x64.exe','CC0FF0EB1DC3F5188AE6300FAEF32BF5BEEBA4BDD6E8E445A9184072096B713B'),@('ViGEmBus_1.22.0_x64_x86_arm64.exe','89220A7865076B342892F98865F3499FB7C4CFD673159E89D352C360FD014C6A'))) {
                $path=Join-Path (Join-Path $SourceRoot 'redist') $entry[0]
                if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $entry[1]) { throw "Dependency hash mismatch: $path" }
                $haystack=$latin.GetString($bytes); $needle=$latin.GetString([IO.File]::ReadAllBytes($path))
                $offset=$haystack.IndexOf($needle,[StringComparison]::Ordinal)
                if ($offset -lt 0 -or $haystack.IndexOf($needle,$offset+1,[StringComparison]::Ordinal) -ge 0) { throw 'Launcher must contain each pinned dependency once.' }
                [Array]::Clear($bytes,$offset,$needle.Length)
            }
        }
        $views=@([Text.Encoding]::GetEncoding(28591).GetString($bytes),[Text.Encoding]::Unicode.GetString($bytes),[Text.Encoding]::BigEndianUnicode.GetString($bytes))
        foreach ($view in $views) {
            foreach ($m in (Get-PublicSensitiveMatches $view)) {
                $allowLicense=($relative -eq 'LICENSES.txt' -and $hash -eq 'E79BDA1B13D17570D456A4D4CC6501CB9831B825FCA34B87FEEB003C58077617' -and $m.Value -ieq 'sam@hocevar.net')
                $nearStart=[Math]::Max(0,$m.Index-24); $near=$view.Substring($nearStart,[Math]::Min(80,$view.Length-$nearStart))
                $allowHost=($relative -eq 'build\host\mevr_host.exe' -and $m.Value -ieq 'token' -and $near -match '(expecting another \\u token to begin|OpenProcessToken\x00|GetTokenInformation\x00|_CancellationToken(?:Registration|Callback)@)')
                $allowMetadata=($relative -eq 'MirrorsEdgeVR.exe' -and $m.Value -ieq 'dima' -and $near -match '\x00(?:set|get)_BackgroundImage(?:Layout)?\x00')
                # UE3 property name TdUIButtonBarButton.BackgroundImageComponent (button-bar fix, 08.12) contains 'dIma' by accident.
                $allowEngineName=($relative -eq 'build\game\d3d9.dll' -and $m.Value -ieq 'dima' -and $near -match 'BackgroundImageComponent')
                if (-not ($allowLicense -or $allowHost -or $allowMetadata -or $allowEngineName)) { throw "Sensitive match in $relative : $($m.Value)" }
            }
        }
    }
    Compress-Archive -Path (Join-Path $package '*') -DestinationPath $tempZip
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive=[IO.Compression.ZipFile]::OpenRead($tempZip)
    try {
        foreach ($relative in @('build\game\d3d9.dll','build\host\mevr_host.exe')) {
            $entry=@($archive.Entries | Where-Object { $_.FullName.Replace('/','\') -eq $relative }) | Select-Object -First 1
            if (-not $entry) { throw "ZIP missing $relative" }
            $stream=$entry.Open(); $sha=[Security.Cryptography.SHA256]::Create()
            try { $actual=[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','') } finally { $stream.Dispose(); $sha.Dispose() }
            if ($actual -ne (Get-FileHash -LiteralPath (Join-Path $SourceRoot $relative) -Algorithm SHA256).Hash) { throw "ZIP hash mismatch: $relative" }
        }
    } finally { $archive.Dispose() }
    $zipHash=(Get-FileHash -LiteralPath $tempZip -Algorithm SHA256).Hash
    Move-Item -LiteralPath $tempZip -Destination $zip
    [IO.File]::WriteAllText("$zip.sha256", "$zipHash  $zipName`r`n", [Text.Encoding]::ASCII)
    $meta=@{ version=$version; zipSha256=$zipHash; dllSha256=(Get-FileHash (Join-Path $SourceRoot 'build\game\d3d9.dll')).Hash; hostSha256=(Get-FileHash (Join-Path $SourceRoot 'build\host\mevr_host.exe')).Hash }
    [IO.File]::WriteAllText((Join-Path $OutputDirectory 'release.json'),($meta | ConvertTo-Json),[Text.UTF8Encoding]::new($false))
    Write-Host "Release created: $zip"
} finally {
    if ((Split-Path $stage -Parent) -ne $OutputDirectory -or -not (Split-Path $stage -Leaf).StartsWith('.stage-')) { throw 'Unsafe stage cleanup' }
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
}
