param([string]$OutputDirectory = (Split-Path $PSScriptRoot -Parent), [switch]$EmbedRequirements)
$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$resources=@()
if ($EmbedRequirements) {
    $redist=Join-Path (Split-Path $PSScriptRoot -Parent) 'redist'
    foreach ($item in @(@('vc_redist.x64.exe','mevr.vc'),@('ViGEmBus_1.22.0_x64_x86_arm64.exe','mevr.vigem'))) {
        $path=Join-Path $redist $item[0]
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing dependency: $path" }
        $resources += "/resource:$path,$($item[1])"
    }
}
& $compiler @resources /nologo /target:winexe /optimize+ /reference:System.Windows.Forms.dll /reference:System.Drawing.dll /reference:System.Web.Extensions.dll "/resource:$PSScriptRoot\background.png,background.png" "/resource:$PSScriptRoot\logo.ico,logo.ico" "/win32icon:$PSScriptRoot\logo.ico" "/out:$OutputDirectory\MirrorsEdgeVR.exe" "$PSScriptRoot\Launcher.cs"
if ($LASTEXITCODE -ne 0) { throw "Launcher compiler failed ($LASTEXITCODE)" }
