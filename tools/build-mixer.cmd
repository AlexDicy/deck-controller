@echo off
rem Builds mixer.lib (the per-application volume helper) and midiq.lib (the MIDI input queue), as a static library so controller.exe carries
rem it with no extra file to deploy. Run from this directory.
setlocal
cd /d "%~dp0"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
  echo could not enter the Visual Studio build environment
  exit /b 1
)
cl /nologo /O2 /W3 /c mixer.c /Fo:mixer.obj
if errorlevel 1 exit /b 1
lib /nologo /out:mixer.lib mixer.obj
if errorlevel 1 exit /b 1
cl /nologo /O2 /W3 /c midiq.c /Fo:midiq.obj
if errorlevel 1 exit /b 1
lib /nologo /out:midiq.lib midiq.obj
if errorlevel 1 exit /b 1
echo built mixer.lib and midiq.lib
