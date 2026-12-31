@echo off
setlocal
title FPV goggles emulator
cd /d "%~dp0.."
echo.
echo   FPV goggles emulator, Update @U@. Type  off  to switch the goggles off, or  help  for more.
echo.

rem --- QEMU, the program that pretends to be the goggles' computer
set "QEMU=%ProgramFiles%\qemu\qemu-system-aarch64.exe"
if exist "%QEMU%" goto haveqemu
echo QEMU is not installed yet. It is free and comes from its own makers.
echo Windows will ask for permission once.
echo.
winget install --id SoftwareFreedomConservancy.QEMU --exact --accept-source-agreements --accept-package-agreements
if exist "%QEMU%" goto haveqemu
echo.
echo QEMU could not be installed by itself. Please install it from https://www.qemu.org/download/#windows
echo into the folder it suggests, then start this again.
goto end
:haveqemu

rem --- Python, only for this folder; nothing is installed
set "PY=%~dp0..\python\tools\python.exe"
if exist "%PY%" goto havepython
echo Getting Python (about 15 MB) into this folder...
curl.exe -fL --retry 3 -o python.zip https://api.nuget.org/v3-flatcontainer/python/3.13.17/python.3.13.17.nupkg
if errorlevel 1 goto nopython
certutil -hashfile python.zip SHA256 | findstr /i "dce409744b088f94c6e37ba41f8100c384c27e029e843237364c602d30d475e5" >nul
if errorlevel 1 goto nopython
if not exist python mkdir python
tar.exe -xf python.zip -C python
del python.zip
if exist "%PY%" goto havepython
:nopython
echo Python could not be downloaded. Check the internet connection and start this again.
goto end
:havepython

"%PY%" -I -X utf8 emulator\run.py %*
:end
echo.
pause
