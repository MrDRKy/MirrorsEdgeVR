$ErrorActionPreference = 'Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$builder=Join-Path $root 'tools\Build-Release.ps1'
if (-not (Test-Path -LiteralPath $builder)) { throw 'Release builder is missing' }
$temp=Join-Path $env:TEMP ('mevr-release-' + [guid]::NewGuid().ToString('N'))
try {
    $src=Join-Path $temp 'source'; $out=Join-Path $temp 'output'
    New-Item -ItemType Directory -Force "$src\tools","$src\build\game","$src\build\host","$src\release","$src\redist" | Out-Null
    foreach ($f in 'MirrorsEdgeVR.exe','installed_vr.ps1','install.ps1','Install-MirrorEdgeVR.cmd','Launch-MirrorEdgeVR.cmd','Uninstall-MirrorEdgeVR.cmd','Update-MirrorEdgeVR.cmd') { [IO.File]::WriteAllText("$src\$f",'safe fixture') }
    foreach ($f in 'pair_check.ps1','Find-MirrorsEdge.ps1','VrTutorialText.ps1','headset_test.ps1','Update-MirrorEdgeVR.ps1','UpdateApply.ps1','UpdateZipSafety.ps1','UpdateTransaction.ps1','UpdateChild.ps1','Install-Requirements.ps1') { [IO.File]::WriteAllText("$src\tools\$f",'safe fixture') }
    foreach ($f in 'LICENSE','NOTICE','LICENSES.txt','VIGEMBUS-LICENSE.txt','README.txt') { [IO.File]::WriteAllText("$src\release\$f",'safe fixture') }
    [IO.File]::WriteAllText("$src\build\game\d3d9.dll",'fake dll')
    [IO.File]::WriteAllText("$src\build\host\mevr_host.exe",'fake host')
    [IO.File]::WriteAllText("$src\VERSION",'0.1.0-beta')
    foreach ($f in 'vc_redist.x64.exe','ViGEmBus_1.22.0_x64_x86_arm64.exe') { Copy-Item (Join-Path $root "redist\$f") "$src\redist\$f" }
    & $builder -SourceRoot $src -OutputDirectory $out
    $zip=Join-Path $out 'MirrorsEdgeVR-v0.1.0-beta.zip'; $meta=Join-Path $out 'release.json'
    if (-not (Test-Path $zip) -or -not (Test-Path "$zip.sha256") -or -not (Test-Path $meta)) { throw 'Missing release outputs' }
    $j=Get-Content $meta -Raw | ConvertFrom-Json
    if ($j.zipSha256 -ne (Get-FileHash $zip).Hash -or $j.dllSha256 -ne (Get-FileHash "$src\build\game\d3d9.dll").Hash) { throw 'Metadata hashes do not match' }
    [IO.File]::WriteAllText("$src\installed_vr.ps1",('C:'+'\Us'+'ers\Private\'+'se'+'cret'))
    $bad=Join-Path $temp 'bad-output'
    $caught=$false; try { & $builder -SourceRoot $src -OutputDirectory $bad } catch { $caught=$true }
    if (-not $caught) { throw 'Privacy gate accepted sensitive input' }
    Write-Host 'PASS release build and negative privacy gate'
} finally { if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force } }
