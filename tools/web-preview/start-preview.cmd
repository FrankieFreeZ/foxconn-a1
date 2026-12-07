@echo off
cd /d "%~dp0"
where py >nul 2>&1
if errorlevel 1 (
    python "%~dp0preview.py" %*
) else (
    py -3 "%~dp0preview.py" %*
)
if errorlevel 1 pause
