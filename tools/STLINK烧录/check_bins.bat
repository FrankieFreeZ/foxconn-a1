@echo off
chcp 65001 >nul
cd /d "%~dp0"

echo.
echo ===== 检查 firmware 目录里的 bin 文件 =====
if not exist "firmware\*.bin" (
    echo   （没有找到 .bin 文件）
) else (
    for %%f in (firmware\*.bin) do @echo   %%~nxf     %%~zf bytes
)

echo.
echo 判定方法：
echo   约 600KB / 61 万字节  = 内核+应用打包 bin  -^> 复制成 ota.bin，用 flash_kernel_ota.bat
echo   约 1.06MB / 1114112 字节 = 完整 all.bin      -^> 复制成 all.bin，用 flash_full_all.bat
echo.
pause
