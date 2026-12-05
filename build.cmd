@echo off
rem Builds the native volume helper, then both programs: the command line and the GUI.
rem Run from anywhere; it changes to its own folder first.
setlocal
cd /d "%~dp0"
call tools\build-mixer.cmd
if errorlevel 1 exit /b 1
call dev.cmd build cli --output deckcontroller-cli.exe %*
if errorlevel 1 exit /b 1
call dev.cmd build gui --output DeckController.exe %*
if errorlevel 1 exit /b 1
call dev.cmd build settings --output DeckControllerSettings.exe %*
