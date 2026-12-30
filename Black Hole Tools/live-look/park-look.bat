@echo off
rem Live look for the Black Hole Analyzer page, with the TP-Link adapter and Open58. Receives only, never transmits.
rem Put this file in the Open58 folder, next to Open58-Web.bat, and double-click it.
rem It takes very short recordings over and over and keeps only the newest four.
setlocal EnableDelayedExpansion
cd /d "%~dp0"
set "KP=build\windows\kp_live.exe"
if not exist "%KP%" (
  echo This file is not in the Open58 folder. Move it next to Open58-Web.bat and try again.
  pause
  exit /b 1
)
if not exist live mkdir live
del /q live\look*.json live\look*.cs16 2>nul
echo.
echo  1. Open "Black Hole Analyzer.html" in Edge or Chrome.
echo  2. Click "Watch live folder" and choose this folder:
echo     %CD%\live
echo.
echo  Type a frequency in MHz to stay on it, for example 5732.
echo  Or just press Enter to go through the whole 5.8 GHz band again and again.
echo  Close this window to stop.
echo.
set "ONE="
set /p "ONE=Frequency: "
set "LIST=5665 5695 5725 5755 5785 5815 5845 5875 5905"
if defined ONE set "LIST=!ONE!"
set /a N=0
set /a BAD=0
:again
for %%F in (%LIST%) do (
  set /a N+=1
  set /a OLD=N-4
  if exist live\look!OLD!.json del /q live\look!OLD!.json
  if exist live\look!OLD!.cs16 del /q live\look!OLD!.cs16
  "%KP%" --watch %%F --kind analog --rate 40 --auto-usb3 --record 0.1 live\look!N! 1>live\log.txt 2>&1
  if exist live\look!N!.json (
    echo %%F MHz  ok
    set /a BAD=0
  ) else (
    echo %%F MHz  nothing recorded
    set /a BAD+=1
  )
  if !BAD! geq 3 goto failed
)
goto again
:failed
echo.
echo Three tries in a row recorded nothing. Is Open58 closed, and is the adapter in a USB 3 port?
echo Details are in live\log.txt
pause
