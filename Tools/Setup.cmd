@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Tools\Bootstrap.ps1" -OpenEditor
if errorlevel 1 (
  echo See Saved\Bootstrap-*.log for details.
  pause
  exit /b 1
)
