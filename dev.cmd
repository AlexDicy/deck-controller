@echo off
rem Runs any ens command with the native helper's library on the linker's search path, so build,
rem test and check all work without setting LIB by hand.
rem
rem   dev.cmd build
rem   dev.cmd test
rem   dev.cmd check
setlocal
cd /d "%~dp0"
set LIB=%~dp0tools
call ens %*
