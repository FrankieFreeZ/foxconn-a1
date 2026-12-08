@echo off
chcp 65001 >nul
cd /d "%~dp0"
set "LOG=%TEMP%\a1_probe.log"

echo.
echo ===== ST-Link probe  (read-only, does NOT write flash) =====
echo.

"openocd\bin\openocd.exe" -s openocd/scripts ^
  -f openocd/scripts/interface/stlink.cfg ^
  -f openocd/scripts/target/MX1290/MX1290_stlink.cfg ^
  -c "init" ^
  -c "shutdown" > "%LOG%" 2>&1

type "%LOG%"

echo.
findstr /I /C:"open failed" /C:"No ST-Link" /C:"LIBUSB_ERROR" /C:"no device found" "%LOG%" >nul 2>&1
if not errorlevel 1 (
  echo ==========================================================
  echo  [HINT] ST-Link not found. Driver missing or broken.
  echo    1. Plug the ST-Link into a USB port.
  echo    2. Run install_driver.bat in this folder ^(click YES on UAC^).
  echo    3. Unplug and replug the ST-Link, then run this again.
  echo  ST-Link is NOT driver-free: a new PC must install the driver.
  echo ==========================================================
  echo.
)

echo ===== How to read the result =====
echo   DPIDR 0x2ba01477 / Cortex-M4  = A1 (EMW3080B), good to flash
echo   DPIDR 0x1ba01477 / Cortex-M3  = that is an STM32F1 board, NOT A1
echo   Target voltage 0V             = A1 not powered / VTref not wired
echo   No ST-Link found              = USB or driver problem, run install_driver.bat
echo.
pause
