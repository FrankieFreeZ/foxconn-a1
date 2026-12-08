@echo off
chcp 65001 >nul
cd /d "%~dp0"

echo.
echo ===== J-Link link probe (read-only, writes nothing) =====
echo.

"openocd\win32\openocd_mico.exe" -f openocd/scripts/interface/jlink_swd.cfg -f openocd/scripts/target/MX1290/MX1290.cfg -c shutdown 2>&1

echo.
echo ===== How to read the output =====
echo   DPIDR 0x2ba01477 / Cortex-M4  = A1 (EMW3080B), safe to flash
echo   DPIDR 0x1ba01477 / Cortex-M3  = STM32F1, NOT A1 - stop
echo   Target voltage 0V             = board not powered / VTref not connected
echo   J-Link not found              = driver missing / replug USB
echo.
pause
