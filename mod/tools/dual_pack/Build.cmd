@echo off
setlocal
where py >nul 2>nul
if errorlevel 1 goto python
py -3 "%~dp0build.py" %*
goto done
:python
python "%~dp0build.py" %*
:done
set "result=%errorlevel%"
if "%~1"=="" pause
exit /b %result%
