@echo off
setlocal
cd /d "%~dp0"
if not defined MSYS2_ROOT set "MSYS2_ROOT=C:\msys64"
set "PATH=%MSYS2_ROOT%\ucrt64\bin;%PATH%"
where g++ >nul 2>nul
if errorlevel 1 (
    echo Missing g++. Install the MSYS2 UCRT64 GCC package. See README.md.
    exit /b 1
)
where mingw32-make >nul 2>nul
if errorlevel 1 (
    echo Missing mingw32-make. Install the MSYS2 UCRT64 Make package. See README.md.
    exit /b 1
)
mingw32-make
if errorlevel 1 exit /b 1
"%~dp0BootSector.exe" %*
