@echo off
setlocal enabledelayedexpansion
rem ============================================================
rem  Build every variant (2..5) sequentially.
rem  Just double-click this file from the drivers/ root.
rem ============================================================

set ROOT=%~dp0
set FAIL=0

for %%V in (2_EthernetDriver 3_VideoDriver 4_TempSensorDriver 5_PrinterDriver) do (
    echo.
    echo ============================================================
    echo  Building %%V
    echo ============================================================
    pushd "%ROOT%%%V"
    call build.bat
    if errorlevel 1 set FAIL=1
    popd
)

echo.
if "%FAIL%"=="1" (
    echo One or more variants failed to build. See log above.
) else (
    echo All variants built successfully.
)
pause
endlocal
