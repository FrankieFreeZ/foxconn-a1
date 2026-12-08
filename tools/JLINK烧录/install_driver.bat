@echo off
chcp 65001 >nul
setlocal EnableExtensions
cd /d "%~dp0"

rem ============================================================
rem  J-Link driver install / repair
rem  Plug the J-Link into USB first, then double-click this file.
rem  SEGGER V4.96 provides the WinUSB-based driver that the
rem  bundled OpenOCD 0.9 talks to through libusb.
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
echo   J-Link driver install / repair
echo ============================================================
echo.

echo [1/4] J-Link devices currently on USB  (VID_1366)
powershell -NoProfile -Command "Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -like 'USB\VID_1366*' } | Select-Object Status,Class,FriendlyName | Format-Table -AutoSize"

echo [2/4] Looking for the bundled SEGGER installer
if not exist "Jlink driver\Setup_JLink_V496.exe" (
    echo    [ERROR] Jlink driver\Setup_JLink_V496.exe not found.
    echo            Copy the WHOLE JLINK folder, not only the .bat files.
    echo.
    pause
    exit /b 1
)
echo    Found: Jlink driver\Setup_JLink_V496.exe
echo    Starting the installer. Click Next / I Agree / Install / Finish.
echo    Do NOT download a newer SEGGER version: new versions disable clone probes.
echo.
start /wait "" "Jlink driver\Setup_JLink_V496.exe"

echo.
echo [3/4] Rescanning hardware to bind the driver
pnputil /scan-devices

echo.
echo [4/4] J-Link devices after install
powershell -NoProfile -Command "Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -like 'USB\VID_1366*' } | Select-Object Status,Class,FriendlyName | Format-Table -AutoSize"

echo.
echo ------------------------------------------------------------
echo  PASS: you see "J-Link driver" with Status OK / Started,
echo        listed under Universal Serial Bus devices.
echo        Then double-click check_env.bat and probe.bat.
echo.
echo  If the device is still Unknown / yellow mark after replug:
echo    fallback = bind WinUSB with the bundled Zadig
echo      1. run "Jlink driver\zadig.exe" as administrator
echo      2. Options - List All Devices
echo      3. pick J-Link in the dropdown
echo      4. target driver = WinUSB, click Replace Driver
echo      5. replug, then run probe.bat
echo    Warning: Zadig replaces the SEGGER driver, so J-Flash and
echo    Keil lose the probe until you reinstall V4.96.
echo ------------------------------------------------------------
echo.
pause
