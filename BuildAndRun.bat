@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Trusted developer launcher. No runners, workflows, installs or uploads.
rem Examples:
rem   BuildAndRun.bat -Godot "C:\Godot\Godot.exe"
rem   BuildAndRun.bat -NoLaunch
rem   BuildAndRun.bat -Config Debug -Validate
pushd "%~dp0" || exit /b 1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\launch_windows.ps1" -Rebuild %*
set "RESULT=%ERRORLEVEL%"
popd
if not "%RESULT%"=="0" (
    echo.
    echo Dating Sim build or launch failed with exit code %RESULT%.
    echo See the error above. Check CMake, Visual Studio C++ tools, local libraries and Godot.
    echo See README.md for setup instructions.
    if /i not "%DATING_NO_PAUSE%"=="1" pause
)
exit /b %RESULT%
