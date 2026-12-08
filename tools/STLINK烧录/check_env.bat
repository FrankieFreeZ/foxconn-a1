@echo off
chcp 65001 >nul
cd /d "%~dp0"
setlocal EnableExtensions

echo ============================================================
echo   A1 flash toolkit - environment check  (read-only)
echo   Nothing is installed, nothing is written to the board.
echo ============================================================
echo.

rem ---- detect which OpenOCD this folder ships (ST-Link or J-Link) ----
set "OCD="
set "VENDOR=unknown"
if exist "openocd\bin\openocd.exe" set "OCD=openocd\bin\openocd.exe"
if not defined OCD if exist "openocd\win32\openocd_mico.exe" set "OCD=openocd\win32\openocd_mico.exe"
if defined OCD set "OCDDIR=%OCD%\.."
if /I "%OCD%"=="openocd\bin\openocd.exe" set "VENDOR=ST-Link build"
if /I "%OCD%"=="openocd\win32\openocd_mico.exe" set "VENDOR=J-Link build"

echo [1/6] Windows version
ver
echo.

echo [2/6] Universal C Runtime (UCRT)
if exist "%SystemRoot%\System32\ucrtbase.dll" echo    OK       ucrtbase.dll found
if not exist "%SystemRoot%\System32\ucrtbase.dll" echo    MISSING  ucrtbase.dll  -  Win7/8.1 need KB2999226 first
echo.

echo [3/6] Built-in tools used by the scripts
where pnputil.exe >nul 2>&1
if errorlevel 1 echo    MISSING  pnputil.exe  -  Win7 lacks /scan-devices, use Win10/11
if not errorlevel 1 echo    OK       pnputil.exe
where powershell.exe >nul 2>&1
if errorlevel 1 echo    MISSING  powershell.exe  -  used only for UAC and log tail
if not errorlevel 1 echo    OK       powershell.exe
where findstr.exe >nul 2>&1
if errorlevel 1 echo    MISSING  findstr.exe
if not errorlevel 1 echo    OK       findstr.exe
echo.

echo [4/6] Bundled OpenOCD  (%VENDOR%)
if not defined OCD echo    MISSING  openocd folder - copy the WHOLE folder, not only .bat files
if defined OCD echo    OK       %OCD%
if defined OCD for %%D in (libusb-1.0.dll libftdi1.dll libhidapi-0.dll) do if exist "%OCDDIR%\%%D" echo    OK       %%D
echo    NOTE   OpenOCD is portable: no installer, no Python, no Java,
echo           no Visual C++ redist, no Keil needed on a new PC.
echo.

echo [5/6] Can OpenOCD start on THIS PC
if not defined OCD goto skipver
"%OCD%" --version > "%TEMP%\a1_env_ver.txt" 2>&1
if errorlevel 1 echo    FAILED   see %TEMP%\a1_env_ver.txt
if not errorlevel 1 echo    OK       version line below
findstr /I /C:"Open On-Chip Debugger" "%TEMP%\a1_env_ver.txt"
goto afterver
:skipver
echo    SKIPPED  no OpenOCD in this folder
:afterver
echo.

echo [6/6] Debug probe driver status
echo    ST-Link = USB\VID_0483 , J-Link = USB\VID_1366
powershell -NoProfile -Command "Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -like 'USB\VID_0483*' -or $_.InstanceId -like 'USB\VID_1366*' } | Select-Object Status,Class,FriendlyName | Format-Table -AutoSize"
echo    No table above = probe not plugged in, or driver not installed.
echo    Status Unknown / yellow mark = driver problem.
echo.

echo ============================================================
echo   Next steps
echo     1^) something MISSING above  == read the hint on that line
echo     2^) probe driver not OK      == run install_driver.bat (ST-Link)
echo     3^) all OK                   == run probe.bat, then flash_bin.bat
echo ============================================================
echo.
pause
