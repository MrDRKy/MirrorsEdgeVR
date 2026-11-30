param([string]$OutputDirectory = (Split-Path $PSScriptRoot -Parent))
$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
& $compiler /nologo /target:winexe /optimize+ /reference:System.Windows.Forms.dll /reference:System.Drawing.dll /reference:System.Web.Extensions.dll "/resource:$PSScriptRoot\background.png,background.png" "/resource:$PSScriptRoot\logo.ico,logo.ico" "/win32icon:$PSScriptRoot\logo.ico" "/out:$OutputDirectory\MirrorsEdgeVR.exe" "$PSScriptRoot\Launcher.cs"
if ($LASTEXITCODE -ne 0) { throw "Launcher compiler failed ($LASTEXITCODE)" }
