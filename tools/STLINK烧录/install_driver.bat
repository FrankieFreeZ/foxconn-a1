@echo off
chcp 65001 >nul
setlocal EnableExtensions
cd /d "%~dp0"

rem ============================================================
rem  ST-Link driver install / repair  (USB VID_0483 PID_3748)
rem  Plug the ST-Link into USB first, then double-click this file.
rem ============================================================

net session >nul 2>&1
if errorlevel 1 (
    echo.
    echo [INFO] Administrator rights required, requesting elevation...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

echo.
echo ============================================================
echo   ST-Link driver install / repair
echo ============================================================
echo.

set "ST_INSTALLER="
if exist "driver\STSW-LINK009\dpinst_amd64.exe" set "ST_INSTALLER=driver\STSW-LINK009\dpinst_amd64.exe"
if exist "driver\dpinst_amd64.exe"             set "ST_INSTALLER=driver\dpinst_amd64.exe"

if defined ST_INSTALLER (
    echo [1/3] Official ST installer found: %ST_INSTALLER%
    "%ST_INSTALLER%" /S /SE
    echo       done, exit code %errorlevel%
) else (
    if not exist "driver_backup\stlink_dbg_winusb.inf" (
        echo [ERROR] driver_backup\stlink_dbg_winusb.inf not found.
        echo         Copy the WHOLE STLINK folder, not only the .bat files.
        echo.
        pause
        exit /b 1
    )
    echo [1/3] Registering driver from driver_backup via pnputil...
    pnputil /add-driver "driver_backup\stlink_dbg_winusb.inf" /install
    echo       exit code %errorlevel%  ^(already installed may report exists^)
)

echo.
echo [2/3] Rescanning hardware to bind the driver...
pnputil /scan-devices

echo.
echo [3/3] Devices with VID_0483:
powershell -NoProfile -Command "Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -like 'USB\VID_0483*' } | Select-Object Status,Class,FriendlyName | Format-Table -AutoSize"

echo.
echo ------------------------------------------------------------
echo  PASS: you see "STM32 STLink" or "STMicroelectronics STLink
echo        dongle" with Status OK / Started.
echo        Then double-click probe.bat to check the SWD link.
echo.
echo  Still Unknown or yellow mark:
echo    1. Replug the ST-Link, try another USB port, avoid hubs.
echo    2. Download STSW-LINK009 from ST, unzip it into
echo       driver\STSW-LINK009\ then run this script again.
echo    3. Do NOT use Zadig to replace the driver.
echo ------------------------------------------------------------
echo.
pause
