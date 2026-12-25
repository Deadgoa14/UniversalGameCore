@echo off
setlocal
cd /d "%~dp0"
if not defined UE_SDKS_ROOT if exist "Saved\UE59SDK\HostWin64\Win64\VS2026" set "UE_SDKS_ROOT=%CD%\Saved\UE59SDK"
set "PROJECT=%CD%\Examples\UniversalGameStarter\UniversalGameStarter.uproject"
if not exist "%PROJECT%" exit /b 1
start "" "%PROJECT%"
