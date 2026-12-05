@echo off
rem Runs any ens command from the workspace root, which is where `tools/mixer` resolves from.
rem
rem   dev.cmd build
rem   dev.cmd test
rem   dev.cmd check
setlocal
cd /d "%~dp0"
rem The 'ens' on PATH may be an older one that reads ens.package itself and rejects 'subsystem'.
rem The newest installed toolchain reads it correctly.
if exist "%USERPROFILE%\.ens\toolchains\0.19.0\ens.exe" set "PATH=%USERPROFILE%\.ens\toolchains\0.19.0;%PATH%"
call ens %*
