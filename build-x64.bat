@echo off
rem breakCloud: build the 64-bit VST3 and Standalone with MSVC + Ninja.
rem Double-click this file. The full log goes to build-x64-log.txt.
setlocal EnableExtensions
cd /d "%~dp0"
rem Some tools (VS telemetry, mspdbsrv) stay alive and keep their output file open.
rem So each run and each step gets its own log file, and the main log never goes to a child process.
set "VSCMD_SKIP_SENDTELEMETRY=1"
set "RUN=%RANDOM%"
set "LOGDIR=%~dp0build-x64-logs"
if not exist "%LOGDIR%" mkdir "%LOGDIR%"
set "LOG=%LOGDIR%\run-%RUN%.txt"
set "CFGLOG=%LOGDIR%\run-%RUN%-configure.txt"
set "BLDLOG=%LOGDIR%\run-%RUN%-build.txt"
echo breakCloud x64 build  %DATE% %TIME% > "%LOG%"
echo %LOG%> "%LOGDIR%\latest.txt"

rem --- Find Visual Studio / Build Tools with the C++ tools
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo ERROR: vswhere.exe not found. Install Visual Studio Build Tools with C++. >> "%LOG%"
    goto :fail
)
set "VSPATH="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH (
    echo ERROR: no Visual Studio install with the C++ tools. >> "%LOG%"
    goto :fail
)
echo Visual Studio: %VSPATH% >> "%LOG%"

rem --- 64-bit environment (this is the important part)
call "%VSPATH%\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 -no_logo > nul 2>&1
if errorlevel 1 (
    echo ERROR: VsDevCmd.bat failed. >> "%LOG%"
    goto :fail
)

rem --- Prefer the CMake and Ninja that come with Visual Studio
set "VSCMAKE=%VSPATH%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
set "VSNINJA=%VSPATH%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
if exist "%VSCMAKE%\cmake.exe" set "PATH=%VSCMAKE%;%PATH%"
if exist "%VSNINJA%\ninja.exe" set "PATH=%VSNINJA%;%PATH%"

echo. >> "%LOG%"
echo --- tools >> "%LOG%"
for /f "delims=" %%i in ('where cl 2^>nul') do echo cl: %%i >> "%LOG%"
for /f "delims=" %%i in ('where cmake 2^>nul') do echo cmake: %%i >> "%LOG%"
for /f "delims=" %%i in ('where ninja 2^>nul') do echo ninja: %%i >> "%LOG%"
for /f "delims=" %%i in ('cmake --version 2^>nul') do echo %%i >> "%LOG%"
echo VSCMD_ARG_TGT_ARCH=%VSCMD_ARG_TGT_ARCH% >> "%LOG%"
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo ERROR: the environment is not x64. >> "%LOG%"
    goto :fail
)

rem --- Reuse the JUCE copy from an earlier build if there is one
set "JUCEARG="
if exist "%~dp0build\_deps\juce-src\CMakeLists.txt" set "JUCEARG=-DBREAKCLOUD_JUCE_DIR=%~dp0build\_deps\juce-src"
if exist "%~dp0build-x64\_deps\juce-src\CMakeLists.txt" set "JUCEARG="
if defined JUCEARG set "JUCEARG=%JUCEARG:\=/%"

echo. >> "%LOG%"
echo --- configure >> "%LOG%"
echo Configuring (this can take a few minutes the first time)...
if defined JUCEARG (
    cmake -S . -B build-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release "%JUCEARG%" > "%CFGLOG%" 2>&1
) else (
    cmake -S . -B build-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release > "%CFGLOG%" 2>&1
)
if errorlevel 1 (
    echo ERROR: configure failed. See %CFGLOG% >> "%LOG%"
    set "TAILLOG=%CFGLOG%"
    goto :fail
)

echo. >> "%LOG%"
echo --- build >> "%LOG%"
echo Building (5-10 minutes the first time)...
cmake --build build-x64 --target breakCloud_VST3 breakCloud_Standalone > "%BLDLOG%" 2>&1
if errorlevel 1 (
    echo ERROR: build failed. See %BLDLOG% >> "%LOG%"
    set "TAILLOG=%BLDLOG%"
    goto :fail
)

set "BIN=%~dp0build-x64\breakCloud_artefacts\Release\VST3\breakCloud.vst3\Contents\x86_64-win\breakCloud.vst3"
if not exist "%BIN%" (
    echo ERROR: build finished but the 64-bit plugin is missing. >> "%LOG%"
    goto :fail
)

echo. >> "%LOG%"
echo SUCCESS: 64-bit VST3 built. >> "%LOG%"
echo %BIN% >> "%LOG%"
echo.
echo SUCCESS. Next: double-click install-vst3.bat, then rescan plug-ins in Live.
echo Log: %LOG%
pause
exit /b 0

:fail
echo.
if not defined TAILLOG set "TAILLOG=%LOG%"
echo BUILD FAILED. Last lines of %TAILLOG%:
echo ------------------------------------------------------------
powershell -NoProfile -Command "Get-Content -Tail 30 '%TAILLOG%'"
echo ------------------------------------------------------------
echo Full log: %LOG%
pause
exit /b 1
