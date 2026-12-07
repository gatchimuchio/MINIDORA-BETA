@echo off
setlocal enableextensions disabledelayedexpansion
pushd "%~dp0..\..\.." || exit /b 1

set "SOURCE_COMMIT="
for /f "tokens=*" %%i in ('git rev-parse --verify HEAD') do set "SOURCE_COMMIT=%%i"
if not defined SOURCE_COMMIT (
    >&2 echo The source commit could not be identified.
    goto failed
)
set "SOURCE_SHORT="
for /f "tokens=*" %%i in ('git rev-parse --verify --short=12 HEAD') do set "SOURCE_SHORT=%%i"
if not defined SOURCE_SHORT (
    >&2 echo The source commit identifier could not be shortened.
    goto failed
)
set "DIRTY="
for /f "delims=" %%i in ('git status --porcelain=v1 --untracked-files=all') do set "DIRTY=1"
if defined DIRTY (
    >&2 echo Build the installer from a clean committed source tree.
    goto failed
)

call c\build.cmd
if errorlevel 1 goto failed

set "MAKENSIS="
set "NSIS_ROOT="
if exist "%ProgramFiles(x86)%\NSIS\makensis.exe" set "NSIS_ROOT=%ProgramFiles(x86)%\NSIS"
if not defined NSIS_ROOT if exist "%ProgramFiles%\NSIS\makensis.exe" set "NSIS_ROOT=%ProgramFiles%\NSIS"
if not defined NSIS_ROOT if exist "c\build\tools\nsis\nsis-3.13\makensis.exe" set "NSIS_ROOT=%CD%\c\build\tools\nsis\nsis-3.13"
if defined NSIS_ROOT set "MAKENSIS=%NSIS_ROOT%\makensis.exe"
if not defined MAKENSIS (
    >&2 echo NSIS 3.13 is required to create the Windows installer. It is a build-time dependency only.
    goto failed
)
set "NSIS_VERSION="
for /f "tokens=*" %%i in ('"%MAKENSIS%" /VERSION') do set "NSIS_VERSION=%%i"
if not "%NSIS_VERSION%"=="v3.13" (
    >&2 echo Expected NSIS v3.13; found %NSIS_VERSION%.
    goto failed
)

if not exist "c\dist\." mkdir "c\dist"
(
    echo MINIDORA_VERSION=0.1.0-dev.C90
    echo SOURCE_COMMIT=%SOURCE_COMMIT%
    echo WINDOWS_BUILD=MSVC C17 x64
    echo INSTALLER_BUILDER=NSIS 3.13
) > "c\dist\BUILD-INFO-%SOURCE_SHORT%.txt"
"%MAKENSIS%" /V2 "/DPROJECT_ROOT=%CD%" "/DNSIS_ROOT=%NSIS_ROOT%" /DPRODUCT_VERSION=0.1.0-dev.C90 /DSOURCE_COMMIT=%SOURCE_COMMIT% /DSOURCE_SHORT=%SOURCE_SHORT% c\package\windows\minidora.nsi
if errorlevel 1 goto failed

popd
exit /b 0

:failed
popd
exit /b 1
