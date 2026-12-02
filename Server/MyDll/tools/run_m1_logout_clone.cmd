@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "ROOT=C:\MuRetM1DsCapture\M1LogoutSql"
set "SQLCMD=C:\Archivos de programa\Microsoft SQL Server\100\Tools\Binn\SQLCMD.EXE"
if /i not "%~dp0"=="%ROOT%\" exit /b 10
if not exist "%SQLCMD%" exit /b 11
if /i "%~1"=="stage" goto stage
if /i "%~1"=="baseline" goto baseline
if /i "%~1"=="repair" goto repair
if /i "%~1"=="readback" goto readback
exit /b 12

:stage
if not exist "%ROOT%\stage_m1_logout_clone.sql" exit /b 20
for %%F in (stage.log MuOnline-before-repair.bak MuOnlineM1LogoutLab.mdf MuOnlineM1LogoutLab.ldf) do (
    if exist "%ROOT%\%%F" exit /b 21
)
"%SQLCMD%" -S "lpc:." -E -d master -l 5 -t 110 -b -W -s "|" -i "%ROOT%\stage_m1_logout_clone.sql" > "%ROOT%\stage.log" 2>&1
exit /b %ERRORLEVEL%

:baseline
set "PHASE=baseline"
goto qualify

:repair
set "PHASE=repair"
goto qualify

:readback
set "PHASE=readback"

:qualify
if not exist "%ROOT%\MuOnline-before-repair.bak" exit /b 30
if not exist "%ROOT%\qualify_m1_logout_%PHASE%.sql" exit /b 31
if exist "%ROOT%\%PHASE%-sql.log" exit /b 32
echo %~2| findstr.exe /r /x /c:"[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]" >nul || exit /b 33
set "FixtureTag=%~2"
"%SQLCMD%" -S "lpc:." -E -d MuOnlineM1LogoutLab -l 5 -t 30 -b -W -s "|" -i "%ROOT%\qualify_m1_logout_%PHASE%.sql" > "%ROOT%\%PHASE%-sql.log" 2>&1
exit /b %ERRORLEVEL%
