@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "SOURCE=C:\MuServer"
set "ROOT=C:\MuRetM1WndProc"
set "GS=%ROOT%\GameServer"
set "PAYLOAD=C:\MuRetM1WndProc.payload.dll"

if exist "%ROOT%" exit /b 10
if not exist "%PAYLOAD%" exit /b 11
if not exist "%SOURCE%\Data\Serverinfo.dat" exit /b 12
if not exist "%SOURCE%\GameServer\gameserver.exe" exit /b 13
mkdir "%GS%" || exit /b 14
for %%F in (gameserver.exe mumsg.dll mx_config.ini) do (
    copy /b "%SOURCE%\GameServer\%%F" "%GS%\%%F" >> "%ROOT%\stage.log" || exit /b 15
)
copy /b "%PAYLOAD%" "%GS%\MyDll.dll" >> "%ROOT%\stage.log" || exit /b 16
xcopy "%SOURCE%\Data" "%ROOT%\Data\" /E /I /H /Q >> "%ROOT%\stage.log" 2>&1
if errorlevel 1 exit /b 17
mkdir "%GS%\Log" || exit /b 18
mkdir "%GS%\Error" || exit /b 19
(
    echo [Observer]
    echo Enabled=1
    echo Receive=1
    echo Send=1
    echo WindowProcedure=1
) > "%GS%\debug_mydll.ini"
if errorlevel 1 exit /b 20
> "%ROOT%\staged.ok" echo STAGED_NEW_COPY_NO_START
if errorlevel 1 exit /b 21
exit /b 0
