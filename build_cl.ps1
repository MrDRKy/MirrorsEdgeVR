param(
    [Parameter(Mandatory)][ValidateSet('x86', 'x64')][string]$Arch,
    [Parameter(Mandatory)][string]$Out,           # путь к .exe/.dll
    [Parameter(Mandatory)][string[]]$Src,
    [string[]]$Extra = @(),                       # дополнительные ключи cl/link, напр. /LD
    [string[]]$Include = @(),
    [ValidateSet('MT','MD')][string]$Crt = 'MT'
)
$ErrorActionPreference = 'Stop'
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'
$inst = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
$outDir = Split-Path -Parent $Out
New-Item -ItemType Directory -Force $outDir | Out-Null
$obj = Join-Path $outDir ("obj_" + [IO.Path]::GetFileNameWithoutExtension($Out) + "_$Arch")
New-Item -ItemType Directory -Force $obj | Out-Null
$srcs = ($Src | % { '"' + $_ + '"' }) -join ' '
$incs = ($Include | % { '/I"' + $_ + '"' }) -join ' '
$extra = $Extra -join ' '
$cmd = "set `"PATH=%PATH%;$inst`" && call `"$vcvars`" $Arch >nul && cl /nologo /std:c++17 /EHsc /W3 /O2 /$Crt $incs /Fo`"$obj\\`" /Fe`"$Out`" $srcs $extra 2>&1"
$o = cmd /c $cmd
$o | Select-String -Pattern 'error|warning C4[0-9]{3}: .*unreferenced' -SimpleMatch:$false | Select-Object -First 20 | ForEach-Object { $_.Line }
if ($LASTEXITCODE -ne 0) { $o | Select-String -Pattern 'error' | Select-Object -First 12 | ForEach-Object { $_.Line.Substring(0,[Math]::Min(300,$_.Line.Length)) }; throw "build failed ($Arch)" }
Write-Host "built $Out"
