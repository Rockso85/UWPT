@echo off
rem Deploys the signed package to the console. Usage: deploy.bat <console-ip> [pin]
rem The first pairing needs the pin from Dev Home > Show Visual Studio Pin; later
rem deploys only need the IP. The console must trust PTPCDev.cer (make-cert.ps1) first.
setlocal
if "%~1"=="" (
  echo usage: deploy.bat ^<console-ip^> [pin]
  exit /b 2
)
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "SDKVER=10.0.26100.0"
set "DEPLOY=%SDK%\bin\%SDKVER%\x64\WinAppDeployCmd.exe"
if not exist "%DEPLOY%" set "DEPLOY=WinAppDeployCmd.exe"

if "%~2"=="" (
  "%DEPLOY%" install -file "%~dp0UWPT.msix" -ip %1
) else (
  "%DEPLOY%" install -file "%~dp0UWPT.msix" -ip %1 -pin %2
)
exit /b %errorlevel%
