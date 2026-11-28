@echo off
setlocal
cd /d "%~dp0"

set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (
  echo [ERROR] Visual Studio 2022 x64 build tools not found.
  exit /b 1
)
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1

if not exist bin mkdir bin
if not exist bin\assets mkdir bin\assets
if not exist obj mkdir obj

echo [1/2] Compiling Vpaper Lite...
cl /nologo /O2 /EHsc /MD /W3 /DUNICODE /D_UNICODE /DSPOUT_IMPORT_DLL ^
   /Ithird_party\spout\include /Ithird_party\spout\include\SpoutDX ^
   /Foobj\ src\*.cpp /Fe:bin\VpaperLite.exe /link /SUBSYSTEM:WINDOWS ^
   d3d11.lib dxgi.lib windowscodecs.lib winmm.lib comdlg32.lib ^
   gdi32.lib user32.lib ole32.lib shell32.lib psapi.lib ^
   third_party\spout\lib\SpoutDX.lib
if errorlevel 1 (
  echo [ERROR] Compilation failed.
  exit /b 1
)

echo [2/2] Copying runtime files...
copy /Y third_party\spout\bin\*.dll bin\ >nul
if exist config.ini copy /Y config.ini bin\config.ini >nul
if exist assets\*.png copy /Y assets\*.png bin\assets\ >nul

echo.
echo Done. Run bin\VpaperLite.exe
endlocal
