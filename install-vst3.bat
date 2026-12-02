@echo off
rem breakCloud: copy the 64-bit VST3 into the system VST3 folder.
rem It asks for administrator rights (Windows UAC prompt).
setlocal EnableExtensions

net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

set "SRC=%~dp0build-x64\breakCloud_artefacts\Release\VST3\breakCloud.vst3"
set "DST=%ProgramW6432%\Common Files\VST3\breakCloud.vst3"

if not exist "%SRC%\Contents\x86_64-win\breakCloud.vst3" (
    echo The 64-bit plugin was not found. Run build-x64.bat first.
    pause
    exit /b 1
)

if exist "%DST%" (
    echo Replacing the old breakCloud.vst3 in the VST3 folder...
    rmdir /s /q "%DST%"
    if exist "%DST%" (
        echo Could not replace it. Close Ableton Live and try again.
        pause
        exit /b 1
    )
)

xcopy "%SRC%" "%DST%\" /e /i /y /q
if errorlevel 1 (
    echo Copy failed.
    pause
    exit /b 1
)

echo.
echo Installed: %DST%
echo In Live: Settings ^> Plug-Ins ^> Use VST3 Plug-In System Folders = On, then Rescan.
pause
