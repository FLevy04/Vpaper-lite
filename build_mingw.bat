@echo off
setlocal
echo === Building V-PaperLite with MinGW-w64 / w64devkit (Release) ===

where cmake >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] CMake not found in PATH!
    pause
    exit /b 1
)

where g++ >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] g++ ^(MinGW-w64^) not found in PATH!
    pause
    exit /b 1
)

set GENERATOR=MinGW Makefiles
where ninja >nul 2>nul
if %ERRORLEVEL% EQU 0 (
    set GENERATOR=Ninja
)

echo Using CMake Generator: %GENERATOR%
if not exist build_mingw mkdir build_mingw

cmake -B build_mingw -G "%GENERATOR%" -DCMAKE_BUILD_TYPE=Release
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] CMake configure failed.
    pause
    exit /b 1
)

cmake --build build_mingw -j4
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Build failed.
    pause
    exit /b 1
)

echo.
echo [SUCCESS] Standalone executable built at: build_mingw\V-PaperLite.exe
pause
