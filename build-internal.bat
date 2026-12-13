@echo off
setlocal
set "SKEET_ROOT=%~dp0"
set "SKEET_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%SKEET_VSWHERE%" (
    echo Install Visual Studio 2022 Build Tools with Desktop development with C++.
    exit /b 1
)
set "SKEET_VS="
set "SKEET_VS_RESULT=%TEMP%\skeet-vswhere-%RANDOM%-%RANDOM%.txt"
"%SKEET_VSWHERE%" -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath > "%SKEET_VS_RESULT%"
for /f "usebackq delims=" %%i in ("%SKEET_VS_RESULT%") do set "SKEET_VS=%%i"
del /q "%SKEET_VS_RESULT%" >nul 2>&1
if not defined SKEET_VS (
    echo Visual Studio 2022 C++ x64 tools were not found.
    exit /b 1
)
set "SKEET_CMAKE=%SKEET_VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%SKEET_CMAKE%" (
    echo Install the C++ CMake tools component in Visual Studio Installer.
    exit /b 1
)
call "%SKEET_VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
"%SKEET_CMAKE%" -S "%SKEET_ROOT%." -B "%SKEET_ROOT%build\internal" -G "Visual Studio 17 2022" -A x64 -DSKEET_BUILD_INTERNAL=ON %*
if errorlevel 1 exit /b 1
"%SKEET_CMAKE%" --build "%SKEET_ROOT%build\internal" --config Release --target SkeetCS2 --parallel
if errorlevel 1 exit /b 1
echo Built: %SKEET_ROOT%bin\skeet.vip.dll
exit /b 0
