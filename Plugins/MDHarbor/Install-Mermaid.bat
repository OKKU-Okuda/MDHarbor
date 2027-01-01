@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem @file Install-Mermaid.bat
rem Prefer a verified local installation or npm cache. Ask before the first download.
rem Keep literal exclamation marks in Windows paths and never evaluate arguments as commands.
set "POWERSHELL_TELEMETRY_OPTOUT=1"
set "POWERSHELL_UPDATECHECK=Off"
set "ERRORLEVEL="
set "MDH_ROOT=%~dp0"
set "MDH_ARG1=%~1"
set "MDH_ARG2=%~2"
set "MDH_ARG3=%~3"
set "MDH_ARG4=%~4"
rem Use only the Windows installation or a system-wide PowerShell 7 installation.
set "MDH_PWSH=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
set "MDH_POLICY=-ExecutionPolicy RemoteSigned"
if not exist "%MDH_PWSH%" (
    set "MDH_PWSH=%ProgramFiles%\PowerShell\7\pwsh.exe"
    set "MDH_POLICY="
)
setlocal EnableDelayedExpansion
set "MDH_NO_PAUSE="
set "MDH_MODE="
set "MDH_ARCHIVE="
set "MDH_NEEDS_PATH="
set "MDH_RESULT=2"
for %%N in (1 2 3 4) do if /i "!MDH_ARG%%N!"=="-NoPause" set "MDH_NO_PAUSE=1"
if defined MDH_ARG4 goto :usage

rem Resolve only the documented options. Silent operation alone cannot authorize network access.
for %%N in (1 2 3) do if defined MDH_ARG%%N (
    set "MDH_TOKEN=!MDH_ARG%%N!"
    if /i "!MDH_TOKEN!"=="-NoPause" (
        rem No prompt when invoked by a script.
    ) else if defined MDH_MODE (
        goto :usage
    ) else if /i "!MDH_TOKEN:~-4!"==".tgz" (
        if "!MDH_TOKEN:~0,2!"=="\\" goto :usage
        if "!MDH_TOKEN:~0,2!"=="//" goto :usage
        if not "!MDH_TOKEN:://=!"=="!MDH_TOKEN!" goto :usage
        set "MDH_ARCHIVE=!MDH_TOKEN!"
        set "MDH_NEEDS_PATH="
        set "MDH_MODE=Archive"
    ) else if defined MDH_NEEDS_PATH (
        goto :usage
    ) else if /i "!MDH_TOKEN!"=="-ArchivePath" (
        set "MDH_NEEDS_PATH=1"
    ) else if /i "!MDH_TOKEN!"=="-Check" (
        set "MDH_MODE=Check"
    ) else if /i "!MDH_TOKEN!"=="-FromCache" (
        set "MDH_MODE=Cache"
    ) else if /i "!MDH_TOKEN!"=="-AllowDownload" (
        set "MDH_MODE=Online"
    ) else (
        goto :usage
    )
)
if defined MDH_NEEDS_PATH goto :usage
if not defined MDH_MODE if defined MDH_NO_PAUSE set "MDH_MODE=Cache"

rem The execution policy applies only to this child process. Group Policy still takes precedence.
if not exist "!MDH_PWSH!" (
    echo Windows PowerShell 5.1 or a system-wide installation of PowerShell 7 is required. 1>&2
    goto :finish
)
set "MDH_SCRIPT=!MDH_ROOT!Tools\Mermaid\Install-Mermaid.ps1"
if not exist "!MDH_SCRIPT!" (
    echo Missing Tools\Mermaid\Install-Mermaid.ps1. Copy the complete plugin folder. 1>&2
    goto :finish
)

rem All paths share the same pinned integrity checks and preserve different local files.
if "!MDH_MODE!"=="Check" (
    "!MDH_PWSH!" -NoLogo -NoProfile -NonInteractive !MDH_POLICY! -File "!MDH_SCRIPT!" -Check
) else if "!MDH_MODE!"=="Archive" (
    "!MDH_PWSH!" -NoLogo -NoProfile -NonInteractive !MDH_POLICY! -File "!MDH_SCRIPT!" -ArchivePath "!MDH_ARCHIVE!"
) else if "!MDH_MODE!"=="Cache" (
    "!MDH_PWSH!" -NoLogo -NoProfile -NonInteractive !MDH_POLICY! -File "!MDH_SCRIPT!" -FromCache
) else if "!MDH_MODE!"=="Online" (
    "!MDH_PWSH!" -NoLogo -NoProfile -NonInteractive !MDH_POLICY! -File "!MDH_SCRIPT!" -AllowDownload
) else (
    "!MDH_PWSH!" -NoLogo -NoProfile !MDH_POLICY! -File "!MDH_SCRIPT!" -PromptForDownload
)
set "MDH_RESULT=!errorlevel!"
if "!MDH_RESULT!"=="0" (
    echo Mermaid is ready. Enable Mermaid in MDHarbor settings and choose "Check again" if needed.
) else (
    echo Mermaid was not installed. Existing files have not been replaced. 1>&2
    echo If script policy blocked setup, ask your administrator about running the verified local script. 1>&2
    echo If a file differs, back it up outside the plugin and retry with the original archive. 1>&2
)
goto :finish

:usage
echo Usage: Install-Mermaid.bat [ -FromCache ^| -AllowDownload ^| -Check ^| [-ArchivePath] local-package.tgz ] [-NoPause] 1>&2
echo Double-click to check installed files and the npm cache, then approve a download if needed. 1>&2
echo Use -AllowDownload to preapprove the pinned download. -NoPause alone stays offline. 1>&2
echo Drag mermaid-11.14.0.tgz onto this file to install from a local package. 1>&2

:finish
if not defined MDH_NO_PAUSE pause
exit /b !MDH_RESULT!
