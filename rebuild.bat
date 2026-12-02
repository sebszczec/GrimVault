@echo off
rem Compiles GrimVault (game module + DungeonLoader plugin) and reopens the editor on the Dungeon map.
rem Usage: rebuild.bat            build, then open the editor
rem        rebuild.bat nolaunch   build only

setlocal
call "%~dp0find_ue.bat"
if errorlevel 1 (
    pause
    exit /b 1
)
set "PROJECT=%~dp0GrimVault\GrimVault.uproject"

tasklist /FI "IMAGENAME eq UnrealEditor.exe" | find /I "UnrealEditor.exe" >nul
if not errorlevel 1 (
    echo Unreal Editor is running. Close it first - Live Coding blocks the build.
    pause
    exit /b 1
)

call "%UE%\Build\BatchFiles\Build.bat" GrimVaultEditor Win64 Development "-Project=%PROJECT%" -WaitMutex -NoHotReloadFromIDE
if errorlevel 1 (
    echo.
    echo Build FAILED - see the first "error C" line above.
    pause
    exit /b 1
)

echo.
echo Build succeeded.
if /I "%~1"=="nolaunch" exit /b 0

echo Opening the editor on /Game/Maps/Dungeon - click Rebuild on the dungeon actor or press Play.
start "" "%UE%\Binaries\Win64\UnrealEditor.exe" "%PROJECT%" /Game/Maps/Dungeon
