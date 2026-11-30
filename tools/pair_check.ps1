# Проверка и идентификация пары артефактов сборки (game\d3d9.dll + host\mevr_host.exe) для run_me_vr.bat.
# Ничего не меняет и ничего не запускает: только проверка полноты, пути и SHA256. Выход: 0 — пара готова, 1 — остановка.
# Аргументы: -PairDir <каталог пары> [-RequireInstallMatch] [-Game <каталог игры>]
# -RequireInstallMatch — для запуска с noinstall: сверяет установленную d3d9.dll с парой до старта (молчаливый старый файл запрещён).
param(
    [Parameter(Mandatory=$true)][string]$PairDir,
    [switch]$RequireInstallMatch,
    [string]$Game = 'C:\Games\Mirrors Edge'
)
$ErrorActionPreference = 'Stop'
function Fail([string]$msg) { Write-Host "ОШИБКА: $msg"; exit 1 }
# Если PSModulePath окружения переопределён (например, PowerShell 7), встроенный модуль с Get-FileHash не грузится — подключаем по абсолютному пути.
if (-not (Get-Command Get-FileHash -ErrorAction SilentlyContinue)) {
    Import-Module "$env:WINDIR\System32\WindowsPowerShell\v1.0\Modules\Microsoft.PowerShell.Utility\Microsoft.PowerShell.Utility.psd1" -ErrorAction SilentlyContinue
    if (-not (Get-Command Get-FileHash -ErrorAction SilentlyContinue)) { Fail 'Get-FileHash недоступен (нарушен PSModulePath); хеши проверить нельзя' }
}
if (-not (Test-Path -LiteralPath $PairDir -PathType Container)) { Fail "каталог пары не найден: $PairDir" }
$dll = Join-Path $PairDir 'game\d3d9.dll'
$hostExe = Join-Path $PairDir 'host\mevr_host.exe'
$missing = @()
if (-not (Test-Path -LiteralPath $dll)) { $missing += $dll }
if (-not (Test-Path -LiteralPath $hostExe)) { $missing += $hostExe }
if ($missing.Count -gt 0) { Fail ("неполная пара, недостающие файлы: " + [Environment]::NewLine + ($missing -join [Environment]::NewLine)) }
$dllHash = (Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash
$hostHash = (Get-FileHash -LiteralPath $hostExe -Algorithm SHA256).Hash
$pairAbs = (Resolve-Path -LiteralPath $PairDir).Path
Write-Host "пара сборки: $pairAbs"
Write-Host "  d3d9.dll : $dll"
Write-Host "             SHA256 $dllHash"
Write-Host "  mevr_host: $hostExe"
Write-Host "             SHA256 $hostHash"
if ($RequireInstallMatch) {
    $installed = Join-Path $Game 'Binaries\d3d9.dll'
    if (-not (Test-Path -LiteralPath $installed)) { Fail "установленной d3d9.dll нет ($installed): запуск с noinstall отменён; запусти без noinstall" }
    $installedHash = (Get-FileHash -LiteralPath $installed -Algorithm SHA256).Hash
    Write-Host "  установлена: $installed"
    Write-Host "               SHA256 $installedHash"
    if ($installedHash -ne $dllHash) { Fail "установленная d3d9.dll не из этой пары: noinstall запустил бы старую сборку; запусти без noinstall" }
}
exit 0
