@echo off
setlocal
call "%~dp0Build.cmd" --ui-only %*
set "result=%errorlevel%"
if "%~1"=="" pause
exit /b %result%
