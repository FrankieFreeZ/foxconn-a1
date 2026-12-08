@echo off
chcp 65001 >nul
cd /d "%~dp0"
echo ============================================================
echo  擦除 A1 配置区 + 重刷免费固件 (ST-Link / OpenOCD)
echo ============================================================
echo.
if not exist firmware\ota.bin (
  echo [错误] 缺少 firmware\ota.bin, 请先把 FX_A1_v1.2.bin 复制成该文件名
  goto :end
)
if not exist firmware\param_zero.bin (
  echo [错误] 缺少 firmware\param_zero.bin (16KB 全 0x00 镜像)
  goto :end
)

echo [1/2] 写坏 PARAMETER1 配置区 (分区 6, 物理 0xC8000) ...
openocd\bin\openocd.exe -s openocd/scripts ^
  -f openocd/scripts/interface/stlink.cfg ^
  -f openocd/scripts/target/MX1290/MX1290_stlink.cfg ^
  -f sflash_write.tcl ^
  -c "sflash_init MK3080B" ^
  -c "program_sflash firmware/param_zero.bin 0 0x4000 6 0x0 0x04" ^
  -c "program_sflash_done 6" ^
  -c "reset run" -c "shutdown" > log_reset_cfg.txt 2>&1
if errorlevel 1 (
  echo [警告] 配置区写入返回非零, 请查看 log_reset_cfg.txt
) else (
  echo       完成
)

echo [2/2] 重刷免费固件到分区 2 ...
openocd\bin\openocd.exe -s openocd/scripts ^
  -f openocd/scripts/interface/stlink.cfg ^
  -f openocd/scripts/target/MX1290/MX1290_stlink.cfg ^
  -f sflash_write.tcl ^
  -c "sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0" ^
  -c "reset run" -c "shutdown" > log_reflash.txt 2>&1
if errorlevel 1 (
  echo [错误] 固件重刷失败, 请查看 log_reflash.txt
) else (
  echo       完成
)

echo.
echo 结果检查:
findstr /C:"Result: OK" log_reflash.txt | find /C "Result: OK"
echo 若上面数字 ^> 0 且无 Error, 即成功。
echo.
echo 下一步: 拔掉 SWD 四线 -^> A1 断电再上电 -^> 连 A1_xxxx 热点(192.168.4.1) 配网
:end
pause
