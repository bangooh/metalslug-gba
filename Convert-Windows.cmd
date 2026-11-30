@echo off
setlocal
cd /d "%~dp0"
where wsl.exe >nul 2>nul
if errorlevel 1 (
 echo Install and configure WSL first. See CONVERTER.md.
 pause
 exit /b 1
)
for /f "delims=" %%P in ('wsl.exe wslpath -u "%CD%"') do set "CONVERTER_DIR=%%P"
if not defined CONVERTER_DIR exit /b 1
wsl.exe --cd "%CONVERTER_DIR%" bash ./Convert.sh --console
set "RESULT=%ERRORLEVEL%"
pause
exit /b %RESULT%
