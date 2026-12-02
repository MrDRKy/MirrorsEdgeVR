function Export-MevrDependency([string]$Launcher,[string]$Directory,[string]$Name,[string]$Resource,[string]$Expected) {
    $path=Join-Path $Directory $Name
    if ((Test-Path -LiteralPath $path -PathType Leaf) -and (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -eq $Expected) { return $path }
    $assembly=[Reflection.Assembly]::LoadFile([IO.Path]::GetFullPath($Launcher))
    $stream=$assembly.GetManifestResourceStream($Resource)
    if (-not $stream) { throw "Bundled installer is missing: $Name" }
    try {
        $sha=[Security.Cryptography.SHA256]::Create()
        try { $actual=[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','') } finally { $sha.Dispose() }
        if ($actual -ne $Expected) { throw "Bundled installer failed verification: $Name" }
        $stream.Position=0; New-Item -ItemType Directory -Force -Path $Directory | Out-Null
        $out=[IO.File]::Open($path,[IO.FileMode]::Create)
        try { $stream.CopyTo($out) } finally { $out.Dispose() }
    } finally { $stream.Dispose() }
    return $path
}
function Start-MevrDependency([string]$Path, [string]$Arguments) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Bundled installer is missing: $Path" }
    $process=Start-Process -FilePath $Path -ArgumentList $Arguments -Verb RunAs -Wait -PassThru
    if ($process.ExitCode -notin @(0,3010,1638)) { throw "Installer exit code $($process.ExitCode)" }
}
function Install-MevrRequirements([string]$Directory, [string]$Launcher = (Join-Path $PSScriptRoot 'MirrorsEdgeVR.exe')) {
    $missing=@()
    if (-not (Test-VcRuntime)) {
        try { Start-MevrDependency (Export-MevrDependency $Launcher $Directory 'vc_redist.x64.exe' 'mevr.vc' 'CC0FF0EB1DC3F5188AE6300FAEF32BF5BEEBA4BDD6E8E445A9184072096B713B') '/install /quiet /norestart' } catch { Write-Host "Visual C++ installer: $($_.Exception.Message)" }
        if (-not (Test-VcRuntime)) { $missing += 'Microsoft Visual C++ Redistributable (x64) — run redist\vc_redist.x64.exe' }
    }
    if (-not (Test-ViGEmBus)) {
        try { Start-MevrDependency (Export-MevrDependency $Launcher $Directory 'ViGEmBus_1.22.0_x64_x86_arm64.exe' 'mevr.vigem' '89220A7865076B342892F98865F3499FB7C4CFD673159E89D352C360FD014C6A') '/exenoui /qn /norestart' } catch { Write-Host "ViGEmBus installer: $($_.Exception.Message)" }
        if (-not (Test-ViGEmBus)) { $missing += 'ViGEmBus driver — run redist\ViGEmBus_1.22.0_x64_x86_arm64.exe' }
    }
    return $missing
}
