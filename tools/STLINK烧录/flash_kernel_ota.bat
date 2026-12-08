@echo off
chcp 65001 >nul
cd /d "%~dp0"

echo.
echo ===== A1 / EMW3080B  ST-Link  FLASH  (kernel partition only) =====
echo Put your packaged firmware as: firmware\ota.bin
echo (this is the .bin built by pack.sh, e.g. FX_A1_v1.2.bin)
echo.

if not exist "firmware\ota.bin" (
    echo [ERROR] firmware\ota.bin not found!
    pause
    exit /b 1
)

"openocd\bin\openocd.exe" -s openocd/scripts ^
  -f openocd/scripts/interface/stlink.cfg ^
  -f openocd/scripts/target/MX1290/MX1290_stlink.cfg ^
  -f sflash_write.tcl ^
  -c "sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0" ^
  -c "reset run" ^
  -c "shutdown" > log_kernel.txt 2>&1

echo ---- OpenOCD log (log_kernel.txt) ----
type log_kernel.txt
echo.
echo Done. Check the log for "Result: OK".
pause
