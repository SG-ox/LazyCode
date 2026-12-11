@echo off
rem ===========================================================================
rem  Builds kbm2pad.exe on this PC and puts it in the "dist" folder.
rem
rem    build.bat          build
rem    build.bat run      build, then start the app
rem    build.bat clean    throw away the old build first (fixes odd errors)
rem
rem  Needs, once: Visual Studio 2022 Build Tools (C++) and Git. See the end of
rem  this file, or desktop\README.md, for the one-line install commands.
rem ===========================================================================
setlocal EnableExtensions
set "SELF=%~nx0"
cd /d "%~dp0"

set "RUN="
set "CLEAN="
for %%a in (%*) do (
  if /i "%%~a"=="run" set "RUN=1"
  if /i "%%~a"=="clean" set "CLEAN=1"
)

rem --- Find Visual Studio's C++ tools ----------------------------------------
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vs
set "VSPATH="
for /f "usebackq tokens=*" %%i in (`""%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do set "VSPATH=%%i"
if not defined VSPATH goto no_vs
call "%VSPATH%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 goto no_vs

where cmake >nul 2>nul
if errorlevel 1 goto no_cmake
where git >nul 2>nul
if errorlevel 1 goto no_git

rem --- Build ------------------------------------------------------------------
if defined CLEAN if exist build-desktop rmdir /s /q build-desktop
if not exist build-desktop\CMakeCache.txt (
  echo Setting up the build. The first time downloads ImGui, ViGEmClient and JSON, about a minute.
  cmake -S desktop -B build-desktop -A x64
  if errorlevel 1 goto failed
)
cmake --build build-desktop --config Release --parallel
if errorlevel 1 goto failed

if not exist dist mkdir dist
copy /y build-desktop\Release\kbm2pad.exe dist\kbm2pad.exe >nul
if errorlevel 1 goto locked

echo.
echo Done: %CD%\dist\kbm2pad.exe
if defined RUN start "" "%CD%\dist\kbm2pad.exe"
if not defined RUN call :maybe_pause
exit /b 0

rem --- Problems ---------------------------------------------------------------
:no_vs
echo.
echo Visual Studio C++ build tools were not found. Install them once, from a
echo PowerShell or Command Prompt window, then run build.bat again:
echo.
echo   winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
echo.
goto pause_fail

:no_cmake
echo.
echo CMake was not found. Run the Visual Studio Installer, choose Modify on
echo "Build Tools 2022" and tick "C++ CMake tools for Windows".
goto pause_fail

:no_git
echo.
echo Git was not found. Install it once, then open a new window and run build.bat again:
echo.
echo   winget install Git.Git
echo.
goto pause_fail

:locked
echo.
echo The build worked, but dist\kbm2pad.exe could not be replaced because it is
echo running. Close kbm2pad and run build.bat again.
goto pause_fail

:failed
echo.
echo The build failed. The error is above. If it mentions a cache or generator,
echo try: build.bat clean
goto pause_fail

:pause_fail
call :maybe_pause
exit /b 1

:maybe_pause
rem Keep the window open when started by double-click, so the message can be read.
echo %cmdcmdline% | find /i "%SELF%" >nul
if not errorlevel 1 pause
exit /b 0
