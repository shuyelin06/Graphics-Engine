@echo off
start "" /MIN powershell.exe -NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File "%~dp0scripts\launcher\Launcher.ps1" %*
exit /b 0
