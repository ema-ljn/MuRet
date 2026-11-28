@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "SOURCE=C:\MuServer"
set "ROOT=C:\MuRetM0M1"
set "GS=%ROOT%\F1QualifiedGameServer"
set "PAYLOAD=C:\WINDOWS\Temp\muret-m0-m1-entry.dll"

if exist "%ROOT%" exit /b 10
if not exist "%PAYLOAD%" exit /b 11
if not exist "%SOURCE%\Data\Serverinfo.dat" exit /b 12
for %%F in (gameserver.exe mumsg.dll mx_config.ini) do if not exist "%SOURCE%\GameServer\%%F" exit /b 13
mkdir "%GS%" || exit /b 14
for %%F in (gameserver.exe mumsg.dll mx_config.ini) do (
    copy /b "%SOURCE%\GameServer\%%F" "%GS%\%%F" >> "%ROOT%\stage.log" || exit /b 15
    fc /b "%SOURCE%\GameServer\%%F" "%GS%\%%F" >> "%ROOT%\stage.log" || exit /b 16
)
for %%F in (mx_itemdrop.ini foxcfg.ini loader.ini ERpt.exe msado15.dll) do (
    if exist "%SOURCE%\GameServer\%%F" copy /b "%SOURCE%\GameServer\%%F" "%GS%\%%F" >> "%ROOT%\stage.log" || exit /b 17
)
copy /b "%PAYLOAD%" "%GS%\MyDll.dll" >> "%ROOT%\stage.log" || exit /b 18
fc /b "%PAYLOAD%" "%GS%\MyDll.dll" >> "%ROOT%\stage.log" || exit /b 19
xcopy "%SOURCE%\Data" "%ROOT%\Data\" /E /I /H /Q >> "%ROOT%\stage.log" 2>&1
if errorlevel 1 exit /b 20
mkdir "%GS%\Log" || exit /b 21
mkdir "%GS%\Error" || exit /b 22
(
    echo [Observer]
    echo Enabled=1
    echo Receive=1
    echo Send=1
    echo WindowProcedure=1
) > "%GS%\debug_mydll.ini"
if errorlevel 1 exit /b 23
> "%ROOT%\staged.ok" echo STAGED_ENTRY_COPY_NO_START
if errorlevel 1 exit /b 24
exit /b 0
