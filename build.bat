@echo off
setlocal
echo === Building V-PaperLite (Release x64) ===

where cmake >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] CMake not found! Please install CMake or Visual Studio C++ CMake tools.
    pause
    exit /b 1
)

if not exist build mkdir build
cmake -B build -A x64
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] CMake configure failed. Ensure Visual Studio 2022/2019 Desktop C++ workload is installed.
    pause
    exit /b 1
)

cmake --build build --config Release
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Build failed.
    pause
    exit /b 1
)

echo.
echo [SUCCESS] Executable built at: build\Release\V-PaperLite.exe
pause
