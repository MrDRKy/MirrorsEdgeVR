$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$tmp=Join-Path $env:TEMP ('mevr-custom-update-'+[guid]::NewGuid().ToString('N'))
$old=@{LOCALAPPDATA=$env:LOCALAPPDATA; USERPROFILE=$env:USERPROFILE}
try {
 $pkg=Join-Path $tmp 'pkg'; $payload=Join-Path $tmp 'payload'; $game=Join-Path $tmp 'game'; $desk=Join-Path $tmp 'desk'; $cfg=Join-Path $tmp 'cfg'; $custom=Join-Path $tmp 'custom'
 New-Item -ItemType Directory -Force "$game\Binaries",$desk,$cfg,"$custom\game","$custom\host" | Out-Null
 foreach($d in @($pkg,$payload)) {
  New-Item -ItemType Directory -Force "$d\build\game","$d\build\host","$d\tools" | Out-Null
  foreach($f in 'installed_vr.ps1','install.ps1','Launch-MirrorEdgeVR.cmd') { Copy-Item "$root\$f" $d }
  foreach($f in 'pair_check.ps1','Find-MirrorsEdge.ps1','VrTutorialText.ps1','Update-MirrorEdgeVR.ps1','UpdateApply.ps1','UpdateTransaction.ps1','UpdateZipSafety.ps1','UpdateChild.ps1') { Copy-Item "$root\tools\$f" "$d\tools" }
 }
 [IO.File]::WriteAllText("$pkg\VERSION",'0.1.0-beta'); [IO.File]::WriteAllText("$payload\VERSION",'0.1.1-beta')
 [IO.File]::WriteAllText("$pkg\build\game\d3d9.dll",'base dll'); [IO.File]::WriteAllText("$pkg\build\host\mevr_host.exe",'base host')
 [IO.File]::WriteAllText("$payload\build\game\d3d9.dll",'new dll'); [IO.File]::WriteAllText("$payload\build\host\mevr_host.exe",'new host')
 [IO.File]::WriteAllText("$custom\game\d3d9.dll",'custom dll'); [IO.File]::WriteAllText("$custom\host\mevr_host.exe",'custom host')
 [IO.File]::WriteAllText("$game\Binaries\MirrorsEdge.exe",'game')
 $env:LOCALAPPDATA=Join-Path $tmp 'local'; $env:USERPROFILE=Join-Path $tmp 'profile'
 $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\installed_vr.ps1" -Install -Game $game -PairDir $custom -DesktopDirectory $desk -ConfigDir $cfg 2>&1
 if ($LASTEXITCODE -ne 0) { throw "fixture install failed: $out" }
 $zip=Join-Path $tmp 'MirrorsEdgeVR-v0.1.1-beta.zip'; Compress-Archive "$payload\*" $zip
 $sha="$zip.sha256"; [IO.File]::WriteAllText($sha,((Get-FileHash $zip).Hash+'  '+(Split-Path $zip -Leaf)))
 $feed=Join-Path $tmp 'feed.json'; @(@{tag_name='v0.1.1-beta';draft=$false;assets=@(@{name=(Split-Path $zip -Leaf);browser_download_url=$zip},@{name=(Split-Path $sha -Leaf);browser_download_url=$sha})}) | ConvertTo-Json -Depth 5 | Set-Content $feed -Encoding UTF8
 $state=Get-Content "$pkg\build\installed-vr\state.json" -Raw | ConvertFrom-Json
 $pinned=Join-Path $pkg ('build\installed-vr\'+$state.DllHash.Substring(0,16)+'-'+$state.HostHash.Substring(0,16))
 [IO.File]::WriteAllText("$pinned\host\mevr_host.exe",'corrupt')
 $prior=$ErrorActionPreference; $ErrorActionPreference='Continue'
 try { $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\tools\Update-MirrorEdgeVR.ps1" -Apply -FeedOverride $feed -TestConfigDir $cfg -TestDesktopDirectory $desk 2>&1; $bad=$LASTEXITCODE } finally { $ErrorActionPreference=$prior }
 if ($bad -eq 0 -or (Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'custom dll') { throw 'Corrupt pinned pair was accepted' }
 [IO.File]::WriteAllText("$pinned\host\mevr_host.exe",'custom host')
 $prior=$ErrorActionPreference; $ErrorActionPreference='Continue'
 try { $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\tools\Update-MirrorEdgeVR.ps1" -Apply -FeedOverride $feed -TestConfigDir $cfg -TestDesktopDirectory $desk -TestFault FailAfterInstall 2>&1; $bad=$LASTEXITCODE } finally { $ErrorActionPreference=$prior }
 if ($bad -eq 0 -or (Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'custom dll' -or (Get-Content "$pkg\VERSION" -Raw).Trim() -ne '0.1.0-beta') { throw 'Custom pair rollback failed' }
 $out=& powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$pkg\tools\Update-MirrorEdgeVR.ps1" -Apply -FeedOverride $feed -TestConfigDir $cfg -TestDesktopDirectory $desk 2>&1
 if ($LASTEXITCODE -ne 0) { throw "update failed: $out" }
 if ((Get-Content "$game\Binaries\d3d9.dll" -Raw) -ne 'custom dll') { throw 'Custom installed DLL was replaced' }
 $state=Get-Content "$pkg\build\installed-vr\state.json" -Raw | ConvertFrom-Json
 if ($state.HostHash -ne (Get-FileHash "$custom\host\mevr_host.exe").Hash -or $state.DllHash -ne (Get-FileHash "$custom\game\d3d9.dll").Hash) { throw 'Custom pinned pair was replaced' }
 if ((Get-Content "$pkg\VERSION" -Raw).Trim() -ne '0.1.1-beta') { throw 'Launcher did not update' }
 Write-Host 'PASS custom pair survives update'
} finally { $env:LOCALAPPDATA=$old.LOCALAPPDATA; $env:USERPROFILE=$old.USERPROFILE }
