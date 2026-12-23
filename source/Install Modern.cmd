@echo off
setlocal
title Angel - Modern vocals
if not exist "%~dp0Modern\setup.ps1" (
  echo Extract the entire Angel-Windows-x64.zip first.
  goto failed
)
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0Modern\setup.ps1"
if errorlevel 1 goto failed
echo Open Angel in Live and select Type - Modern.
timeout /t 8 >nul 2>&1
exit /b 0
:failed
echo Setup did not finish. See the installation guide in README.md.
pause
exit /b 1
