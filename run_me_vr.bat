@echo off
rem Запуск Mirror's Edge VR (марионетка): ставит свежую сборку прокси в игру, поднимает хост и игру. Время не ограничено: закрой игру сам.
rem Параметры: noinstall (первым или вторым аргументом) - не копировать d3d9.dll, если уже стоит нужная сборка; narrowfov - выключить расширенный FOV 140 (как было); phaselock - фпс-проба: Present ведомый такта XR (MEVR_PHASELOCK=1)
rem Пара сборки: единый каталог пары - build (game\d3d9.dll + host\mevr_host.exe); любой аргумент вне списка noinstall/narrowfov/phaselock выбирает пару build\<имя> (пример: run_me_vr.bat feedback-20261124). Preflight и печать абсолютных путей и SHA256 обоих артефактов выполняются на каждом пути. Неполная пара или при noinstall несовпадение установленной d3d9.dll - аварийная остановка ДО любых изменений.
cd /d "%~dp0"
setlocal
set "PAIR="
set "NOINST="
rem Папка игры: сохранённая установщиком (%LOCALAPPDATA%\MeVR\game_path.txt), иначе C:\Games\Mirrors Edge, иначе единственная найденная (tools\Find-MirrorsEdge.ps1)
set "MEGAME="
if not exist tools\Find-MirrorsEdge.ps1 set "MEGAME=C:\Games\Mirrors Edge"
if not defined MEGAME for /f "usebackq delims=" %%G in (`powershell -NoProfile -ExecutionPolicy Bypass -File tools\Find-MirrorsEdge.ps1 -Resolve`) do set "MEGAME=%%G"
if not defined MEGAME (
  echo Папка игры не найдена: запусти Install-MirrorEdgeVR.cmd -Game "папка игры" - запуск отменён.
  pause
  exit /b 1
)
echo папка игры: %MEGAME%
set "A1=%~1"
set "A2=%~2"
if /i "%A1%"=="noinstall" set "NOINST=1"
if not "%A1%"=="" if /i not "%A1%"=="noinstall" if /i not "%A1%"=="narrowfov" if /i not "%A1%"=="phaselock" set "PAIR=%A1%"
if /i "%A2%"=="noinstall" set "NOINST=1"
if not "%A2%"=="" if /i not "%A2%"=="noinstall" if /i not "%A2%"=="narrowfov" if /i not "%A2%"=="phaselock" (
  if defined PAIR (
    echo Два имени пары: %PAIR% и %A2% - неоднозначно, запуск отменён.
    pause
    exit /b 1
  ) else set "PAIR=%A2%"
)
if not defined PAIR set "PAIR=build"
set "PAIRD=%~dp0build\%PAIR%"
if /i "%PAIR%"=="build" set "PAIRD=%~dp0build"
if defined NOINST powershell -NoProfile -ExecutionPolicy Bypass -File tools\pair_check.ps1 -Game "%MEGAME%" -PairDir "%PAIRD%" -RequireInstallMatch
if not defined NOINST powershell -NoProfile -ExecutionPolicy Bypass -File tools\pair_check.ps1 -Game "%MEGAME%" -PairDir "%PAIRD%"
if not "%ERRORLEVEL%"=="0" (
  echo Пара сборки "%PAIR%" неполна или не совпадает с установленной DLL - запуск отменён до изменений.
  pause
  exit /b 1
)
if defined NOINST goto :skipinstall
set "DLLARG= -Dll "%PAIRD%\game\d3d9.dll""
powershell -NoProfile -ExecutionPolicy Bypass -File install.ps1 -Game "%MEGAME%"%DLLARG%
if errorlevel 1 ( echo Установка не удалась - закрой игру и повтори. & pause & exit /b 1 )
powershell -NoProfile -ExecutionPolicy Bypass -File tools\pair_check.ps1 -Game "%MEGAME%" -PairDir "%PAIRD%" -RequireInstallMatch
if errorlevel 1 ( pause & exit /b 1 )
:skipinstall
rem FOV отсечения 140 включён по умолчанию (небо/дымка по глазам исправлены 17.10); narrowfov - выключить (как было)
set "WF=-WideFov"
if /i "%A1%"=="narrowfov" set "WF="
if /i "%A2%"=="narrowfov" set "WF="
set "PL="
if /i "%A1%"=="phaselock" set "PL=-PhaseLock"
if /i "%A2%"=="phaselock" set "PL=-PhaseLock"
set "HOSTARG=-HostExe "%PAIRD%\host\mevr_host.exe""
powershell -NoProfile -ExecutionPolicy Bypass -File tools\headset_test.ps1 -Puppet %WF% %PL% %HOSTARG% -Game "%MEGAME%"
