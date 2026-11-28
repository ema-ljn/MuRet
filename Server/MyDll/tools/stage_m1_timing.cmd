@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "SOURCE=C:\MuRetM0M1"
set "REF=C:\MuRetM3Catalog\OriginalGameServer\MyDll.dll"
set "ROOT=C:\MuRetM1Timing"
set "ORIGINAL=%ROOT%\OriginalGameServer"
set "CANDIDATE=%ROOT%\F1QualifiedGameServer"
set "INSTALLED=C:\MuServer\GameServer"
set "INPUT=%SystemRoot%\Temp"
if /i "%~1"=="stage" goto stage
if not exist "%ROOT%\staged.ok" exit /b 9
if /i "%~1"=="original" goto original
if /i "%~1"=="candidate" goto candidate
if /i "%~1"=="candidate-first" goto candidateFirst
if /i "%~1"=="restore-original" goto restoreOriginal
if /i "%~1"=="restore-candidate" goto restoreCandidate
if /i "%~1"=="recover" goto recover
exit /b 8

:stage
if exist "%ROOT%" exit /b 10
if not exist "%SOURCE%\staged.ok" exit /b 11
if not exist "%REF%" exit /b 12
for %%F in (candidate.dll mx_config.ini fixture.ini chs.cfg) do (
    if not exist "%INPUT%\muret-timing-%%F" exit /b 13
)
mkdir "%ROOT%" || exit /b 14
call :copyGameServer "%ORIGINAL%" "%REF%" || exit /b 15
call :copyGameServer "%CANDIDATE%" "%INPUT%\muret-timing-candidate.dll" || exit /b 16
xcopy "%SOURCE%\Data" "%ROOT%\Data\" /E /I /H /Q > "%ROOT%\data-copy.log" 2>&1
if errorlevel 1 exit /b 17
if not exist "%ROOT%\Data\Lang\chs\commonloc.cfg" exit /b 18
call :copyChecked "%INPUT%\muret-timing-chs.cfg" "%ROOT%\Data\Lang\chs\commonloc.cfg" || exit /b 19
call :copyChecked "%INPUT%\muret-timing-fixture.ini" "%CANDIDATE%\m1-f1-qualification.ini" || exit /b 20
if exist "%SOURCE%\F1QualifiedGameServer\debug_mydll.ini" (
    call :copyChecked "%SOURCE%\F1QualifiedGameServer\debug_mydll.ini" "%CANDIDATE%\debug_mydll.ini" || exit /b 21
)
> "%ROOT%\staged.ok" echo ORIGINAL_AND_RELAY_CANDIDATE_STAGED_NO_LAUNCH
exit /b %ERRORLEVEL%

:original
call :change "%~2" "%INSTALLED%" "%ORIGINAL%"
exit /b %ERRORLEVEL%

:candidate
call :change "%~2" "%ORIGINAL%" "%CANDIDATE%"
exit /b %ERRORLEVEL%

:candidateFirst
call :change "%~2" "%INSTALLED%" "%CANDIDATE%"
exit /b %ERRORLEVEL%

:restoreOriginal
call :change "%~2" "%ORIGINAL%" "%INSTALLED%"
exit /b %ERRORLEVEL%

:restoreCandidate
call :change "%~2" "%CANDIDATE%" "%INSTALLED%"
exit /b %ERRORLEVEL%

:recover
call :emptyGame || exit /b 30
call :absent || exit /b 31
call :launch "%INSTALLED%"
exit /b %ERRORLEVEL%

:change
echo %~1| findstr.exe /r /x /c:"[0-9][0-9]*" >nul || exit /b 32
if not exist "%~3\MyDll.dll" exit /b 33
if not exist "%~3\gameserver.exe" exit /b 34
"%SystemRoot%\System32\wbem\wmic.exe" process where "ProcessId=%~1" get ExecutablePath /value | findstr.exe /i /l /e /c:"ExecutablePath=%~2\gameserver.exe" || exit /b 35
call :emptyGame || exit /b 36
taskkill.exe /PID %~1 || exit /b 37
for /l %%T in (1,1,10) do (
    call :absent
    if not errorlevel 1 goto switchReady
    ping.exe -n 2 127.0.0.1 >nul
)
exit /b 38

:switchReady
call :launch "%~3"
exit /b %ERRORLEVEL%

:launch
start "MuRet M1 timing" /D "%~1" "%~1\gameserver.exe" 127.0.0.1 55970 127.0.0.1 55960 55901
exit /b %ERRORLEVEL%

:emptyGame
netstat.exe -ano -p tcp > "%ROOT%\socket-check.log" || exit /b 1
findstr.exe /i /r /c:"^ *TCP *[^ ]*:55901 .*ESTABLISHED " /c:"^ *TCP *[^ ]*:55901 .*CLOSE_WAIT " "%ROOT%\socket-check.log" >nul
if errorlevel 2 exit /b 2
if not errorlevel 1 exit /b 3
exit /b 0

:absent
tasklist.exe /fo csv /nh /fi "IMAGENAME eq gameserver.exe" > "%ROOT%\process-check.log" || exit /b 1
findstr.exe /i /l /c:"gameserver.exe" "%ROOT%\process-check.log" >nul
if errorlevel 2 exit /b 2
if not errorlevel 1 exit /b 3
exit /b 0

:copyGameServer
mkdir "%~1" || exit /b 1
for %%F in (gameserver.exe mumsg.dll) do (
    call :copyChecked "%SOURCE%\F1QualifiedGameServer\%%F" "%~1\%%F" || exit /b 2
)
for %%F in (mx_itemdrop.ini foxcfg.ini loader.ini ERpt.exe msado15.dll) do (
    if exist "%SOURCE%\F1QualifiedGameServer\%%F" (
        call :copyChecked "%SOURCE%\F1QualifiedGameServer\%%F" "%~1\%%F" || exit /b 3
    )
)
call :copyChecked "%INPUT%\muret-timing-mx_config.ini" "%~1\mx_config.ini" || exit /b 4
call :copyChecked "%~2" "%~1\MyDll.dll" || exit /b 5
mkdir "%~1\Log" || exit /b 6
mkdir "%~1\Error" || exit /b 7
exit /b 0

:copyChecked
copy /b /y "%~1" "%~2" >nul || exit /b 1
fc /b "%~1" "%~2" >nul
exit /b %ERRORLEVEL%
