@echo off
REM ============================================================
REM  One-click build + package launcher for DisableInputGaming
REM  Double-click to run, or pass args through to build.ps1:
REM    build.bat  |  build.bat -Clean  |  build.bat -Version 2.0.0
REM ============================================================

where pwsh >nul 2>nul
if not errorlevel 1 (
    pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
) else (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
)
set RC=%ERRORLEVEL%

echo.
if %RC% NEQ 0 (
    echo Build FAILED - check output above.
) else (
    echo Build OK.
)
echo.
pause
exit /b %RC%
