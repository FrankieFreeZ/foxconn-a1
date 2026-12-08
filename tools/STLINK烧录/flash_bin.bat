@echo off
chcp 65001 >nul
cd /d "%~dp0"
setlocal

rem ================================================================
rem  A1 / EMW3080B  --  flash ONE .bin into kernel partition (script partition 2 / device ID3)
rem  Usage:
rem      flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2wan2.bin
rem  Or simply DRAG a .bin file onto this .bat in Explorer.
rem  Only partition 2 is written. Bootloader / ATE / config area are untouched.
rem ================================================================

if "%~1"=="" (
    echo Usage: flash_bin.bat ^<full path of firmware .bin^>
    echo        You can also drag a .bin file onto this script.
    echo Example: flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2wan2.bin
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
echo ===== A1 ST-Link FLASH : kernel partition only =====
echo Source : %~1
for %%F in ("%~1") do echo Size   : %%~zF bytes
echo.

copy /Y "%~1" "firmware\ota.bin" >nul
if errorlevel 1 (
    echo [ERROR] Copy to firmware\ota.bin failed
    pause
    exit /b 1
)

echo Flashing... (about 30-60 seconds)
"openocd\bin\openocd.exe" -s openocd/scripts ^
  -f openocd/scripts/interface/stlink.cfg ^
  -f openocd/scripts/target/MX1290/MX1290_stlink.cfg ^
  -f sflash_write.tcl ^
  -c "sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0" ^
  -c "reset run" ^
  -c "shutdown" > log_kernel.txt 2>&1

echo.
echo ---- Verify (log_kernel.txt) ----
find /C "Result: OK" log_kernel.txt
echo     OK-count above; expect about 39
echo.
echo ---- Errors (should print nothing) ----
findstr /I /C:"Error" /C:"fail" /C:"timeout" /C:"abort" log_kernel.txt
echo.
echo ---- Last lines ----
powershell -NoProfile -Command "Get-Content log_kernel.txt -Tail 6"
echo.
echo Done. Remove the SWD wires, then power-cycle the board.
pause
