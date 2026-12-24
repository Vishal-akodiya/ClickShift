@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

echo === Building ClickShift (Native Win32 C++, Zero Dependencies) ===

if not exist "build" mkdir build
if not exist "..\publish_native" mkdir ..\publish_native

set "VS_PATH="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        set "VS_PATH=%%i"
    )
)

if not "%VS_PATH%"=="" (
    echo Using MSVC from: %VS_PATH%
    call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
    if errorlevel 1 (
        echo ERROR: Failed to initialize vcvars64.bat
        goto :fail
    )

    echo Compiling resources...
    rc /nologo /fo build\app.res src\app.rc
    if errorlevel 1 goto :fail

    echo Compiling C++ sources ^(/O2 /MT static runtime^)...
    cl /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX ^
       src\main.cpp src\types.cpp src\config.cpp src\input_sender.cpp src\hook_engine.cpp src\system_ctrl.cpp src\edge_glow.cpp ^
       build\app.res ^
       /Fe:..\publish_native\ClickShift.exe ^
       /Fo:build\ ^
       /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib gdiplus.lib shell32.lib comctl32.lib advapi32.lib dwmapi.lib uxtheme.lib ole32.lib
    if errorlevel 1 goto :fail
    goto :success
)

REM Fallback: 64-bit MinGW-w64 (WinLibs)
set "MINGW_BIN="
for /d %%D in ("%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.*") do (
    if exist "%%D\mingw64\bin\g++.exe" set "MINGW_BIN=%%D\mingw64\bin"
)
if not "%MINGW_BIN%"=="" set "PATH=%MINGW_BIN%;%PATH%"

where g++ >nul 2>&1
if errorlevel 1 (
    echo ERROR: Neither MSVC C++ Build Tools ^(cl.exe^) nor MinGW-w64 ^(g++.exe^) found.
    goto :fail
)

echo Using MinGW-w64 from:
where g++

echo Compiling resources ^(windres^)...
windres -I src src\app.rc -O coff -o build\app_res.o
if errorlevel 1 goto :fail

echo Compiling C++ sources ^(g++ -O2 -static -s^)...
g++ -std=c++17 -O2 -Wall -municode -mwindows -static -static-libgcc -static-libstdc++ -s ^
    -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX ^
    src\main.cpp src\types.cpp src\config.cpp src\input_sender.cpp src\hook_engine.cpp src\system_ctrl.cpp src\edge_glow.cpp ^
    build\app_res.o ^
    -o ..\publish_native\ClickShift.exe ^
    -luser32 -lgdi32 -lgdiplus -lshell32 -lcomctl32 -ladvapi32 -ldwmapi -luxtheme -lole32
if errorlevel 1 goto :fail

:success
echo.
echo === SUCCESS ===
for %%F in ("..\publish_native\ClickShift.exe") do echo Built: %%~fF (%%~zF bytes)
echo Requires: NOTHING ^(no .NET, no VC++ Redistributable^).
if /i not "%~1"=="--nopause" pause
exit /b 0

:fail
echo.
echo === BUILD FAILED ===
if /i not "%~1"=="--nopause" pause
exit /b 1
