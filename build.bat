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

rem The exe imports SpoutDX.dll, so a checkout without the vendored SDK either
rem fails to link or produces a binary that cannot load Spout. Check first, and
rem say which file is missing instead of failing later with a generic error.
for %%F in (third_party\spout\lib\SpoutDX.lib third_party\spout\bin\SpoutDX.dll) do (
  if not exist "%%F" (
    echo [ERROR] Missing "%%F".
    echo         The Spout SDK binaries are missing from this checkout.
    echo         Re-clone the repository and make sure third_party\spout is present.
    exit /b 1
  )
)

echo [1/3] Compiling Vpaper Lite...
rem app.rc carries the version resource and app.manifest the trust info; both are
rem embedded so Windows can identify the app instead of guessing about it.
rem rc.exe is used explicitly because cl.exe warns D9024 and treats a .rc passed
rem on the source line as an object file.
rc /nologo /fo obj\app.res src\app.rc
if errorlevel 1 (
  echo [ERROR] Resource compilation failed.
  exit /b 1
)
cl /nologo /O2 /EHsc /MD /W3 /DUNICODE /D_UNICODE /DSPOUT_IMPORT_DLL ^
   /Ithird_party\spout\include /Ithird_party\spout\include\SpoutDX ^
   /Foobj\ src\*.cpp /Fe:bin\VpaperLite.exe ^
   /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:src\app.manifest ^
   obj\app.res ^
   d3d11.lib dxgi.lib windowscodecs.lib winmm.lib comdlg32.lib ^
   gdi32.lib user32.lib ole32.lib shell32.lib psapi.lib ^
   third_party\spout\lib\SpoutDX.lib
if errorlevel 1 (
  echo [ERROR] Compilation failed.
  exit /b 1
)
rem The linker used to leave bin\VpaperLite.exe.manifest behind as a loose file,
rem which means the manifest was never actually inside the exe. Drop leftovers.
if exist bin\VpaperLite.exe.manifest del /q bin\VpaperLite.exe.manifest

echo [2/3] Copying runtime files...
copy /Y third_party\spout\bin\*.dll bin\ >nul
if errorlevel 1 (
  echo [ERROR] Could not copy the Spout DLLs into bin\.
  exit /b 1
)
if not exist bin\SpoutDX.dll (
  echo [ERROR] bin\SpoutDX.dll is missing after the copy step.
  exit /b 1
)
if exist config.ini copy /Y config.ini bin\config.ini >nul
if exist assets\*.png copy /Y assets\*.png bin\assets\ >nul

echo [3/3] Signing...
rem Authenticode is the only thing that turns "unknown publisher" into a real
rem publisher name. Set one of these before running build.bat:
rem   set VPAPER_SIGN_SHA1=<certificate thumbprint>
rem   set VPAPER_SIGN_SUBJECT=<subject name, e.g. CN=FLevy04>
rem tools\make-signing-cert.ps1 creates a self-signed certificate for local use.
rem Unsigned builds are perfectly valid; they just keep the generic warning.
set "SIGNTOOL="
for /f "delims=" %%I in ('where signtool 2^>nul') do if not defined SIGNTOOL set "SIGNTOOL=%%I"
if not defined VPAPER_SIGN_SHA1 if not defined VPAPER_SIGN_SUBJECT goto :nosign
if not defined SIGNTOOL (
  echo [WARN] signtool.exe not found - skipping signing ^(install the Windows SDK^).
  goto :nosign
)
rem A virus scanner can hold the freshly written exe for a moment, which makes
rem signtool fail with "file is being used by another process". Retry a few
rem times instead of leaving the build unsigned.
set "SIGNED="
call :trysign
if not defined SIGNED (
  ping -n 3 127.0.0.1 >nul
  call :trysign
)
if not defined SIGNED (
  ping -n 3 127.0.0.1 >nul
  call :trysign
)
if defined SIGNED (
  echo       Signature applied.
) else (
  echo [WARN] Signing failed - the build is still usable but unsigned.
)
goto :done

:trysign
if defined SIGNED goto :eof
if defined VPAPER_SIGN_SHA1 (
  "%SIGNTOOL%" sign /sha1 "%VPAPER_SIGN_SHA1%" /fd SHA256 /td SHA256 ^
    /tr http://timestamp.digicert.com bin\VpaperLite.exe
) else (
  "%SIGNTOOL%" sign /n "%VPAPER_SIGN_SUBJECT%" /fd SHA256 /td SHA256 ^
    /tr http://timestamp.digicert.com bin\VpaperLite.exe
)
if not errorlevel 1 set "SIGNED=1"
goto :eof

:nosign
echo       Skipped ^(no certificate configured^).

:done
echo.
echo Done. Run bin\VpaperLite.exe
endlocal
