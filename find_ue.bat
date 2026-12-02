@echo off
rem Locates Unreal Engine and sets UE to its "Engine" folder. Used by rebuild.bat and package.bat.
rem Search order:
rem   1. UE_ROOT environment variable
rem   2. UE_ROOT set in ue_path.local.bat next to this script (per machine, not committed)
rem   3. Epic Games Launcher's list of installed engines
rem   4. Registry (HKLM\SOFTWARE\EpicGames\Unreal Engine\<version>)
rem   5. Default install folders
rem UE_ROOT is the engine install folder, e.g. D:\Epic Games\UE_5.8 (a trailing \Engine is also accepted).
rem No setlocal here: UE has to reach the calling script, which does its own setlocal.

set "UE="
set "UE_VERSION=5.8"

if not defined UE_ROOT if exist "%~dp0ue_path.local.bat" call "%~dp0ue_path.local.bat"
if not defined UE_ROOT goto :launcher

rem An explicit setting that is wrong is an error, never silently replaced by another engine.
set "UE_ROOT=%UE_ROOT:"=%"
call :try "%UE_ROOT%"
if defined UE goto :found
echo UE_ROOT is set to "%UE_ROOT%", but Build\BatchFiles\Build.bat was not found there.
echo Fix the UE_ROOT environment variable or ue_path.local.bat.
exit /b 1

:launcher
for /f "usebackq delims=" %%P in (`powershell -NoProfile -Command "$f = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'; if (Test-Path $f) { (Get-Content -Raw $f | ConvertFrom-Json).InstallationList | Where-Object AppName -eq ('UE_' + $env:UE_VERSION) | Select-Object -First 1 -ExpandProperty InstallLocation }"`) do call :try "%%P"
if defined UE goto :found

for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\%UE_VERSION%" /v InstalledDirectory 2^>nul ^| find "InstalledDirectory"') do call :try "%%B"
if defined UE goto :found

call :try "%ProgramFiles%\Epic Games\UE_%UE_VERSION%"
if defined UE goto :found
call :try "%USERPROFILE%\Epic Games\UE_%UE_VERSION%"
if defined UE goto :found

echo Unreal Engine %UE_VERSION% not found.
echo Copy ue_path.local.bat.example to ue_path.local.bat and set your engine folder there,
echo or set the UE_ROOT environment variable.
exit /b 1

:found
echo Using Unreal Engine: %UE%
exit /b 0

rem Sets UE if the given folder is an engine install root or its Engine subfolder.
:try
set "CANDIDATE=%~1"
if "%CANDIDATE:~-1%"=="\" set "CANDIDATE=%CANDIDATE:~0,-1%"
if exist "%CANDIDATE%\Engine\Build\BatchFiles\Build.bat" set "UE=%CANDIDATE%\Engine"
if not defined UE if exist "%CANDIDATE%\Build\BatchFiles\Build.bat" set "UE=%CANDIDATE%"
exit /b 0
