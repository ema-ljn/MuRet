@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "SOURCE=C:\MuServer"
set "ROOT=C:\MuRetM1DsCapture"
set "STOCK=%SOURCE%\GameServer"
set "COPY=%ROOT%\GameServer"
set "EXE=gameserver.exe"
set "RELAY=%M1_RELAY_IPV4%"
set "RELAY_PORT=45960"
set "STOCK_DS_PORT=55960"
set "JOIN_PORT=55970"
set "GAME_PORT=55901"
set "LOCAL=127.0.0.1"
set "PID=%~2"
if /i "%~1"=="stage" goto stage
if not exist "%ROOT%\staged.ok" exit /b 3
if /i "%~1"=="capture" goto capture
if /i "%~1"=="restore" goto restore
if /i "%~1"=="status" goto status
exit /b 2

:stage
if exist "%ROOT%" exit /b 10
if not exist "%SOURCE%\Data\ServerInfo.dat" exit /b 11
mkdir "%COPY%" || exit /b 12
call :stageFiles > "%ROOT%\stage.log" 2>&1
exit /b %ERRORLEVEL%

:stageFiles
for %%F in (%EXE% MyDll.dll mumsg.dll mx_config.ini) do (
    copy /b "%STOCK%\%%F" "%COPY%\%%F" || exit /b 13
    fc /b "%STOCK%\%%F" "%COPY%\%%F" || exit /b 14
)
for %%F in (mx_itemdrop.ini foxcfg.ini loader.ini ERpt.exe msado15.dll) do (
    if exist "%STOCK%\%%F" copy /b "%STOCK%\%%F" "%COPY%\%%F" || exit /b 15
)
xcopy "%SOURCE%\Data" "%ROOT%\Data\" /E /I /H /Q || exit /b 16
mkdir "%COPY%\Log" || exit /b 17
mkdir "%COPY%\Error" || exit /b 18
> "%ROOT%\staged.ok" echo STOCK_CAPTURE_COPY_NO_START
exit /b 0

:capture
if not defined RELAY exit /b 23
set "RUN_LOG=%ROOT%\capture.log"
if exist "%RUN_LOG%" exit /b 20
call :switchToCopy > "%RUN_LOG%" 2>&1
set "STATUS=%ERRORLEVEL%"
>> "%RUN_LOG%" echo CAPTURE_EXIT=%STATUS%
exit /b %STATUS%

:switchToCopy
call :closeGs "%STOCK%\%EXE%"
if errorlevel 1 exit /b 21
start "M1 capture GameServer" /D "%COPY%" "%COPY%\%EXE%" %LOCAL% %JOIN_PORT% %RELAY% %RELAY_PORT% %GAME_PORT%
if not errorlevel 1 exit /b 0
call :startStock
exit /b 22

:restore
set "RUN_LOG=%ROOT%\restore.log"
if /i "%PID%"=="absent" set "RUN_LOG=%ROOT%\restore-absent.log"
if exist "%RUN_LOG%" exit /b 30
call :restoreStock > "%RUN_LOG%" 2>&1
set "STATUS=%ERRORLEVEL%"
>> "%RUN_LOG%" echo RESTORE_EXIT=%STATUS%
exit /b %STATUS%

:restoreStock
if /i "%PID%"=="absent" goto startStock
call :closeGs "%COPY%\%EXE%"
if errorlevel 1 exit /b 31
goto startStock

:startStock
call :gsAbsent
if errorlevel 1 exit /b 32
start "Restored GameServer" /D "%STOCK%" "%STOCK%\%EXE%" %LOCAL% %JOIN_PORT% %LOCAL% %STOCK_DS_PORT% %GAME_PORT%
exit /b %ERRORLEVEL%

:closeGs
echo %PID%| findstr.exe /r /x /c:"[0-9][0-9]*" >nul
if errorlevel 1 exit /b 1
wmic.exe process where "ProcessId=%PID%" get ExecutablePath /value | findstr.exe /i /l /e /c:"ExecutablePath=%~1"
if errorlevel 1 exit /b 1
netstat.exe -ano -p tcp > "%ROOT%\before-close-tcp.log"
if errorlevel 1 exit /b 1
findstr.exe /i /r /c:":%GAME_PORT% .*ESTABLISHED *%PID%$" "%ROOT%\before-close-tcp.log" >nul
if not errorlevel 1 (
    echo Refusing to close GameServer with an established client connection.
    exit /b 1
)
taskkill.exe /PID %PID%
if errorlevel 1 exit /b 1
for /l %%T in (1,1,6) do (
    call :gsAbsent
    if not errorlevel 1 exit /b 0
    ping.exe -n 2 %LOCAL% >nul
)
exit /b 1

:gsAbsent
tasklist.exe /fo csv /nh /fi "IMAGENAME eq %EXE%" > "%ROOT%\gameserver-check.log"
if errorlevel 1 exit /b 1
findstr.exe /i /l /c:"%EXE%" "%ROOT%\gameserver-check.log" >nul
if not errorlevel 1 exit /b 1
exit /b 0

:status
netstat.exe -ano -p tcp | findstr.exe /l /c:":%GAME_PORT% " /c:":%RELAY_PORT% " /c:":45962 " /c:":%STOCK_DS_PORT% " /c:":55962 " > "%ROOT%\capture-endpoints.log"
exit /b %ERRORLEVEL%
