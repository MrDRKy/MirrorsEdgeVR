$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$updater = Join-Path $root 'tools\Update-MirrorEdgeVR.ps1'
if (-not (Test-Path $updater)) { throw 'Update checker is missing' }
$temp = Join-Path $env:TEMP ('mevr-check-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $temp | Out-Null
try {
    [IO.File]::WriteAllText((Join-Path $temp 'VERSION'),'0.1.0-beta')
    $feed = Join-Path $temp 'feed.json'
    [IO.File]::WriteAllText($feed, '[{"tag_name":"v0.1.1-beta","draft":false,"prerelease":true},{"tag_name":"v0.1.0","draft":true},{"tag_name":"v0.1.0-beta","draft":false}]')
    $out = & powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $updater -Check -FeedOverride $feed -Root $temp | ConvertFrom-Json
    if (-not $out.updateAvailable -or $out.latestVersion -ne '0.1.1-beta') { throw 'Beta release was not selected' }
    [IO.File]::WriteAllText($feed, '[{"tag_name":"v0.1.1-beta.2","draft":false},{"tag_name":"v0.1.1-beta.10","draft":false},{"tag_name":"v0.1.1","draft":false}]')
    $out = & powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $updater -Check -FeedOverride $feed -Root $temp | ConvertFrom-Json
    if ($out.latestVersion -ne '0.1.1') { throw 'Stable release must sort above prerelease' }
    [IO.File]::WriteAllText($feed, '[{"tag_name":"v0.1.0-beta","draft":false}]')
    $out = & powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $updater -Check -FeedOverride $feed -Root $temp | ConvertFrom-Json
    if ($out.updateAvailable) { throw 'Current version is incorrectly considered newer' }
    Write-Host 'PASS update check with prerelease and draft'
} finally { if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force } }
