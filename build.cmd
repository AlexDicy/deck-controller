@echo off
rem Builds the native volume helper, then the program, pointing the linker at the helper's library.
rem Run from anywhere; it changes to its own folder first.
setlocal
cd /d "%~dp0"
call tools\build-mixer.cmd
if errorlevel 1 exit /b 1
set LIB=%~dp0tools
call ens build %*
