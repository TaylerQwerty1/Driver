@echo off
setlocal
rem ============================================================
rem  One-click build for variant 4 (TempSensorDriver, KMDF).
rem  Requirements (one-time): Visual Studio 2022 + Windows SDK + WDK.
rem  Just double-click this file.
rem ============================================================

set PROJECT=TempSensorDriver.sln
set CONFIG=Debug
set PLATFORM=x64

set VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe
if not exist "%VSWHERE%" (
    echo [ERROR] vswhere.exe not found at "%VSWHERE%".
    echo Install Visual Studio 2022 ^(any edition^) with the "Desktop development with C++" workload
    echo and the "Windows Driver Kit" extension, then run this script again.
    pause & exit /b 1
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do (
    set MSBUILD=%%i
)

if not defined MSBUILD (
    echo [ERROR] MSBuild not found. Install Visual Studio 2022 with C++ workload + WDK.
    pause & exit /b 1
)

echo Using MSBuild: %MSBUILD%
echo Building %PROJECT% [%CONFIG%^|%PLATFORM%]...
"%MSBUILD%" "%~dp0%PROJECT%" /t:Build /p:Configuration=%CONFIG% /p:Platform=%PLATFORM% /m /nologo /v:m
if errorlevel 1 (
    echo.
    echo [BUILD FAILED]
    pause & exit /b 1
)

echo.
echo [BUILD OK]
echo Driver output:
for /r "%~dp0" %%f in (TempSensorDriver.sys) do echo   %%f
echo.
pause
endlocal
