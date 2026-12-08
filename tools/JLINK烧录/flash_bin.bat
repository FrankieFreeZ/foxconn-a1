@echo off
chcp 65001 >nul
cd /d "%~dp0"
setlocal

rem ================================================================
rem  A1 / EMW3080B  --  J-Link: flash ONE .bin into kernel partition
rem  (script partition 2 = device ID3).  Bootloader / ATE / config untouched.
rem
rem  Usage:
rem      flash_bin.bat E:\A1\bin\FX_A1_v1.2log.bin
rem  Or simply DRAG a .bin file onto this .bat in Explorer.
rem ================================================================

if "%~1"=="" (
    echo Usage: flash_bin.bat ^<full path of firmware .bin^>
    echo        You can also drag a .bin file onto this script.
    echo.
    pause
    exit /b 1
)

if not exist "%~1" (
    echo [ERROR] File not found: %~1
    pause
    exit /b 1
)

echo.
echo ===== A1 J-Link FLASH : kernel partition only =====
echo Source : %~1
for %%F in ("%~1") do echo Size   : %%~zF bytes
echo.

if not exist firmware mkdir firmware
copy /Y "%~1" "firmware\ota.bin" >nul
if errorlevel 1 (
    echo [ERROR] Copy to firmware\ota.bin failed
    pause
    exit /b 1
)

echo Flashing... (30-90 seconds, do NOT unplug)
"openocd\win32\openocd_mico.exe" -f openocd/scripts/interface/jlink_swd.cfg -f openocd/scripts/target/MX1290/MX1290.cfg -f sflash_write.tcl -c "sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0" -c "reset run" -c shutdown > log_kernel.txt 2>&1

echo.
echo ---- Result: OK count (expect about 39) ----
find /C "Result: OK" log_kernel.txt
echo.
echo ---- Errors (should print nothing) ----
findstr /I /C:"Error" /C:"fail" /C:"timeout" /C:"abort" log_kernel.txt
echo.
echo ---- Last lines ----
powershell -NoProfile -Command "Get-Content log_kernel.txt -Tail 8"
echo.
echo Done. Remove the SWD wires, then power-cycle the board.
pause
