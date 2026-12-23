@echo off
setlocal EnableExtensions
cd /d "%~dp0"

set "BUILD_DIR=build"
set "OUTPUT_EXE=%BUILD_DIR%\GoldenStream_artefacts\Release\GoldenStream.exe"

echo ==================================================
echo  GoldenStream 1.2 - Windows 11 Release Builder
echo ==================================================
echo.

where cmake >nul 2>nul
if errorlevel 1 (
  echo ERROR: CMake was not found on PATH.
  echo Install CMake 3.22 or newer and reopen this window.
  goto :fail
)

cmake --version
if errorlevel 1 goto :fail

where cl >nul 2>nul
if errorlevel 1 (
  echo NOTE: cl.exe is not on PATH. CMake will try to locate Visual Studio 2022.
  echo If configuration fails, open this script from a Visual Studio 2022 Developer Command Prompt.
)

echo.
echo [1/3] Configuring x64 Release build...
if defined JUCE_DIR (
  if not exist "%JUCE_DIR%\CMakeLists.txt" (
    echo ERROR: JUCE_DIR does not contain JUCE CMakeLists.txt: %JUCE_DIR%
    goto :fail
  )
  cmake -S . -B "%BUILD_DIR%" -G "Visual Studio 17 2022" -A x64 -DJUCE_DIR="%JUCE_DIR%"
) else (
  echo JUCE 8.0.10 will be fetched from the official JUCE Git repository.
  cmake -S . -B "%BUILD_DIR%" -G "Visual Studio 17 2022" -A x64
)
if errorlevel 1 goto :fail

echo.
echo [2/3] Compiling GoldenStream...
cmake --build "%BUILD_DIR%" --config Release --parallel
if errorlevel 1 goto :fail

echo.
echo [3/3] Verifying executable...
if not exist "%OUTPUT_EXE%" (
  echo ERROR: Build completed but GoldenStream.exe was not found at:
  echo %OUTPUT_EXE%
  goto :fail
)

if not exist dist mkdir dist
copy /y "%OUTPUT_EXE%" "dist\GoldenStream.exe" >nul
if errorlevel 1 goto :fail

echo.
echo ==================================================
echo BUILD SUCCEEDED
echo Executable: %CD%\dist\GoldenStream.exe
echo ==================================================
echo You can now launch dist\GoldenStream.exe.
echo.
pause
exit /b 0

:fail
echo.
echo ==================================================
echo BUILD FAILED
echo Check the FIRST CMake/compiler error above.
echo Common causes: missing Visual Studio C++ workload or blocked JUCE download.
echo ==================================================
pause
exit /b 1
