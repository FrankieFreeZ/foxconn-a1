@echo off
chcp 65001 >nul
cd /d "%~dp0"

echo.
echo ===== A1 / EMW3080B  ST-Link  FLASH  (full all.bin: boot + ota + ate) =====
echo Put complete image as: firmware\all.bin
echo.

if not exist "firmware\all.bin" (
    echo [ERROR] firmware\all.bin not found!
    pause
    exit /b 1
)

echo Splitting all.bin ...
dd.exe bs=1 count=72k  if=firmware/all.bin of=firmware/boot.bin --progress
dd.exe bs=1 count=724k skip=76k if=firmware/all.bin of=firmware/ota.bin  --progress
dd.exe bs=1 count=256k skip=832k if=firmware/all.bin of=firmware/ate.bin  --progress

echo Programming via ST-Link ...
"openocd\bin\openocd.exe" -s openocd/scripts ^
  -f openocd/scripts/interface/stlink.cfg ^
  -f openocd/scripts/target/MX1290/MX1290_stlink.cfg ^
  -f sflash_write.tcl ^
  -c "sflash_write_file firmware/boot.bin 1 0x0 MK3080B 0" ^
  -c "sflash_write_file firmware/ota.bin  2 0x0 MK3080B 0" ^
  -c "sflash_write_file firmware/ate.bin  3 0x0 MK3080B 0" ^
  -c "reset run" ^
  -c "shutdown" > log_full.txt 2>&1

echo ---- OpenOCD log (log_full.txt) ----
type log_full.txt
echo.
echo Done. Check the log for "Result: OK" for all three partitions.
pause
