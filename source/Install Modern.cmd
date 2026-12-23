@echo off
setlocal
title Angel - Modern vocals
if not exist "%~dp0Modern\install-modern.py" (
  echo Extract the entire Angel-Windows-x64.zip first.
  goto failed
)
set "run=py -3.14"
%run% -I -c "import sys; sys.exit(sys.maxsize < 2**32)" >nul 2>&1
if not errorlevel 1 goto choose
set "run=python"
%run% -I -c "import sys; sys.exit(sys.version_info[:2] != (3,14) or sys.maxsize < 2**32)" >nul 2>&1
if errorlevel 1 (
  echo Install Python 3.14 for Windows x64, then run this file again.
  echo https://www.python.org/downloads/windows/
  goto failed
)
:choose
echo Angel Modern downloads both singers and the local rendering tools.
echo Select N for NVIDIA CUDA acceleration or C for the standard CPU setup.
choice /c NC /m "NVIDIA or CPU"
if errorlevel 3 goto failed
if errorlevel 2 goto cpu
if not errorlevel 1 goto failed
%run% -I "%~dp0Modern\install-modern.py" --cuda
goto result
:cpu
%run% -I "%~dp0Modern\install-modern.py" --cpu
:result
if errorlevel 1 goto failed
echo Open Angel in Live and select Type - Modern.
pause
exit /b 0
:failed
echo Setup did not finish. See the installation guide in README.md.
pause
exit /b 1
