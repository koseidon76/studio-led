@echo off
rem Builds the VST3, the app and the tests. Needs Visual Studio Build Tools with C++ and CMake.
setlocal
for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VS=%%I"
if not defined VS (echo Visual Studio Build Tools not found.& exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "TOOLS=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake"
set "PATH=%TOOLS%\CMake\bin;%TOOLS%\Ninja;%PATH%"
cd /d "%~dp0"
rem Set JUCE_DIR to reuse a local copy of JUCE instead of downloading it.
set "OPT="
if defined JUCE_DIR set OPT="-DFETCHCONTENT_SOURCE_DIR_JUCE=%JUCE_DIR:\=/%"
if not exist build\build.ninja cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release %OPT% || exit /b 1
cmake --build build -- -k 0 || exit /b 1
build\StudioLEDTests_artefacts\Release\StudioLEDTests.exe || exit /b 1
echo BUILD OK
