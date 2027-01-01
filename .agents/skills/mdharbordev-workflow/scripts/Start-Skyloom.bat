@echo off
setlocal
rem Open only the sample beside this launcher. Use Start-Skyloom.ps1 for other launch modes.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0Start-Skyloom.ps1" -Mode Editor
if errorlevel 1 (
    echo Build or startup failed. See README.md for engine selection and prerequisites.
    pause
    exit /b 1
)
exit /b 0
