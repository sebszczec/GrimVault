@echo off
rem Packages GrimVault into a standalone Windows .exe via Unreal Automation Tool (RunUAT).
rem Usage: package.bat                           packages Shipping into Builds\Shipping
rem        package.bat Development               packages Development into Builds\Development
rem        package.bat Shipping C:\Builds\Out    packages into a custom output directory

setlocal
call "%~dp0find_ue.bat"
if errorlevel 1 (
    pause
    exit /b 1
)
set "PROJECT=%~dp0GrimVault\GrimVault.uproject"

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Shipping"

if /I "%CONFIG%"=="Shipping" (
    set "CONFIG=Shipping"
    set "EXTRA_FLAGS=-nodebuginfo"
) else if /I "%CONFIG%"=="Development" (
    set "CONFIG=Development"
    set "EXTRA_FLAGS="
) else (
    echo Invalid configuration: "%CONFIG%". Expected Shipping or Development.
    echo Usage: %~nx0 [Shipping^|Development] [OutputDir]
    exit /b 1
)

set "OUT=%~2"
if "%OUT%"=="" set "OUT=%~dp0Builds\%CONFIG%"
if "%OUT:~-1%"=="\" set "OUT=%OUT:~0,-1%"

if not exist "%UE%\Build\BatchFiles\RunUAT.bat" (
    echo RunUAT.bat not found at "%UE%\Build\BatchFiles\RunUAT.bat".
    exit /b 1
)

tasklist /FI "IMAGENAME eq UnrealEditor.exe" | find /I "UnrealEditor.exe" >nul
if not errorlevel 1 (
    echo Unreal Editor is running. Close it first - Live Coding blocks the build.
    pause
    exit /b 1
)

echo Packaging GrimVault (%CONFIG%)...
echo   Project: %PROJECT%
echo   Output:  %OUT%
echo.

call "%UE%\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
    -project="%PROJECT%" ^
    -noP4 -unattended -utf8output ^
    -platform=Win64 -clientconfig=%CONFIG% ^
    -build -cook -stage -pak -archive ^
    -archivedirectory="%OUT%" ^
    -prereqs %EXTRA_FLAGS%

if errorlevel 1 (
    echo.
    echo Package FAILED - see the error lines above.
    pause
    exit /b 1
)

echo.
echo Package succeeded.
echo Executable: %OUT%\Windows\GrimVault.exe
exit /b 0
