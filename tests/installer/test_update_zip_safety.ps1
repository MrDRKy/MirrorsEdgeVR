$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$module=Join-Path $root 'tools\UpdateZipSafety.ps1'
if (-not (Test-Path $module)) { throw 'ZIP safety validator is missing' }
Add-Type -AssemblyName System.IO.Compression
. $module
Add-Type -AssemblyName System.IO.Compression.FileSystem
$tmp=Join-Path $env:TEMP ('mevr-zip-safety-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $tmp | Out-Null
try {
    function Check-Zip([string[]]$Names,[bool]$Safe,[bool]$Symlink=$false) {
        $p=Join-Path $tmp ([guid]::NewGuid().ToString('N')+'.zip')
        $zip=[IO.Compression.ZipFile]::Open($p,[IO.Compression.ZipArchiveMode]::Create)
        try { foreach ($name in $Names) { $e=$zip.CreateEntry($name); if ($Symlink) { $e.ExternalAttributes=[int](-1577058304) } } } finally { $zip.Dispose() }
        $zip=[IO.Compression.ZipFile]::OpenRead($p)
        try { $rejected=$false; try { Test-MevrZipEntries $zip | Out-Null } catch { $rejected=$true } } finally { $zip.Dispose() }
        if ($Safe -eq $rejected) { throw "Unexpected ZIP verdict: $($Names -join ',')" }
    }
    Check-Zip @('VERSION','build/game/d3d9.dll','build/host/mevr_host.exe') $true
    foreach ($bad in @('../escape','/root','C:/x','folder/../../outside','folder/name:ads','AUX.txt','folder/name.','previous/old','build/installed-vr/state.json')) { Check-Zip @($bad) $false }
    Check-Zip @('a.txt','A.TXT') $false
    Check-Zip @('a','a/child.txt') $false
    Check-Zip @('link') $false $true
    Write-Host 'PASS unsafe ZIP paths, collisions and symlink'
} finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
