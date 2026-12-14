@echo off
rem Genera build\soundlator.sln (se abre con Visual Studio 2022 y 2026).
rem El toolset se elige segun el Visual Studio mas reciente instalado:
rem   VS2022 -> v143, VS2026 -> v145. Se puede forzar: setup.bat v143
pushd %~dp0

set TOOLSET=%1
if not "%TOOLSET%"=="" goto :generate

set TOOLSET=v143
set VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe
if not exist "%VSWHERE%" goto :generate
for /f "usebackq tokens=1 delims=." %%v in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion`) do (
    if %%v GEQ 18 set TOOLSET=v145
)

:generate
echo Toolset: %TOOLSET%
tools\premake5.exe vs2022 --msvc=%TOOLSET% || goto :error
popd
exit /b 0

:error
echo Setup failed.
popd
exit /b 1
