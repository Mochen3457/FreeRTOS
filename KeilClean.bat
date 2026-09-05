@echo off
setlocal enabledelayedexpansion

rem ============================================================
rem  KeilClean.bat - Keil project slimming tool
rem  Usage: put this file at the project root and double-click.
rem  It recursively deletes Keil build artifacts in this folder
rem  and ALL subfolders, so you can push a slim repo to GitHub.
rem ============================================================

set "ROOT=%~dp0"
echo.
echo  [KeilClean] Cleaning: %ROOT%
echo ------------------------------------------------------------

rem ---- Group 1: intermediate build files (always safe to delete) ----
set "EXT1=.o .d .crf .dep .lnp .lst .map .htm .bak .plg .tra .iex .s19 .sbr .i .m51 .m66 .cod ._ia .__i .build_log"

rem ---- Group 2: build outputs. Remove an extension below if you want to keep it (e.g. keep .hex for flashing).
rem  NOTE: do NOT add .lib here - prebuilt vendor libraries cannot be recovered once deleted.
set "EXT2=.axf .hex .bin .elf"

rem ---- Group 3: debugger / simulator temp files ----
set "EXT3=.jlink JLinkLog.txt JLinkSettings.ini"

set /a COUNT=0

rem ---- SAFETY: never touch anything inside a .git folder ----
rem  (Windows is case-insensitive: .git\objects would match the "Objects" cleanup!)

for %%E in (%EXT1% %EXT2% %EXT3%) do (
    for /f "delims=" %%F in ('dir /s /b /a-d "%ROOT%*%%~E" 2^>nul ^| findstr /i /v /c:"\.git\\"') do (
        del /f /q "%%F" >nul 2>&1
        if not exist "%%F" (
            set /a COUNT+=1
            echo  del: %%F
        )
    )
)

rem ---- remove build output folders (Keil recreates them on next build) ----
for /f "delims=" %%D in ('dir /s /b /ad "%ROOT%Objects" "%ROOT%Listings" 2^>nul ^| findstr /i /v /c:"\.git\\"') do (
    rd /s /q "%%D" >nul 2>&1
)
if exist "%ROOT%Objects"  rd /s /q "%ROOT%Objects"  >nul 2>&1
if exist "%ROOT%Listings" rd /s /q "%ROOT%Listings" >nul 2>&1

echo ------------------------------------------------------------
echo  [KeilClean] Done. %COUNT% file(s) deleted.
echo.
pause
endlocal
