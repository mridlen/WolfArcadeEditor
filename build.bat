@echo off
rem ---------------------------------------------------------------------------
rem  WolfArcade Editor -- build for Windows.
rem
rem  Double-click this file, or run it from a command prompt.  It calls
rem  tools\build.ps1, which finds MSYS2, checks that the compiler and Qt are
rem  installed, builds, and copies the DLLs the editor needs beside it.
rem
rem  This wrapper exists so that nobody has to know about PowerShell execution
rem  policy: -ExecutionPolicy Bypass applies to this one invocation only and
rem  changes nothing on the machine.
rem
rem  Arguments are passed straight through:
rem      build.bat -Deps           just say what is needed
rem      build.bat -InstallDeps    install the MSYS2 packages
rem      build.bat -Clean          clean first
rem      build.bat -Reconfigure    start the CMake configuration over
rem      build.bat -DebugBuild     debug build
rem      build.bat -Jobs 2         parallel jobs (default: what memory allows)
rem      build.bat -Test           build, then run the tests
rem      build.bat -Run -EditorArgs "maps.wad"   build, then start the editor
rem
rem  Linux, macOS and FreeBSD use tools/build.sh instead.
rem ---------------------------------------------------------------------------

setlocal
set "PS1=%~dp0tools\build.ps1"

if not exist "%PS1%" (
    echo error: %PS1% not found.
    echo        Run this from the top of a WolfArcade Editor checkout.
    set "RC=1"
    goto :hold
)

where powershell >nul 2>&1
if errorlevel 1 (
    echo error: PowerShell was not found on this system.
    echo        Windows 7 and later ship with it.  Without it, build from an
    echo        MSYS2 UCRT64 shell by hand:
    echo            cmake -S . -B build/windows-release -G Ninja
    echo            cmake --build build/windows-release -j2
    set "RC=1"
    goto :hold
)

powershell -NoProfile -ExecutionPolicy Bypass -File "%PS1%" %*
set "RC=%ERRORLEVEL%"

:hold
rem Keep the window open when double-clicked, so the message is readable.
rem cmdcmdline contains /c only when the shell was started for this file.
echo %cmdcmdline% | find /i "/c" >nul && pause
exit /b %RC%
