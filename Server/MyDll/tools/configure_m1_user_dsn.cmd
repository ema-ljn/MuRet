@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "ROOT=C:\MuRetM1WndProc"
set "LOG=%ROOT%\odbc-user-configure.log"
set "DRIVER=SQL Server"
set "DRIVER_PATH=%SystemRoot%\system32\sqlsrv32.dll"
set "ODBC_CONF=%SystemRoot%\system32\odbcconf.exe"
set "ODBC_INSTALL=HKLM\SOFTWARE\ODBC\ODBCINST.INI"
set "ODBC_USER=HKCU\SOFTWARE\ODBC\ODBC.INI"
set "ACCOUNT_NAME=%M1_LAB_ACCOUNT%"
set "DSN=MuOnline"
set "SERVER=(local)"
set "DATABASE=MuOnline"
set "AUTH=Yes"
set "VERIFY=%~dp0verify_m1_user_dsn.vbs"

if not exist "%ROOT%\staged.ok" exit /b 10
if exist "%LOG%" exit /b 11
findstr.exe /x /c:"STAGED_NEW_COPY_NO_START" "%ROOT%\staged.ok" >nul
if errorlevel 1 exit /b 12
if not exist "%VERIFY%" exit /b 14
call :configure > "%LOG%" 2>&1
set "STATUS=%ERRORLEVEL%"
>> "%LOG%" echo USER_DSN_CONFIGURE_EXIT=%STATUS%
exit /b %STATUS%

:configure
if not defined ACCOUNT_NAME exit /b 23
call :checkAccount
if errorlevel 1 exit /b 13

echo SQL_SERVER_ODBC_DRIVER
if not exist "%ODBC_CONF%" exit /b 15
if not exist "%DRIVER_PATH%" exit /b 16
call :expectValue "%ODBC_INSTALL%\ODBC Drivers" "%DRIVER%" "Installed"
if errorlevel 1 exit /b 17
call :expectValue "%ODBC_INSTALL%\%DRIVER%" "Driver" "%DRIVER_PATH%"
if errorlevel 1 exit /b 18

echo USER_DSN_MUST_NOT_EXIST
call :refuseExistingDsn "%ODBC_USER%"
if errorlevel 1 exit /b 19
call :refuseExistingDsn "%PROFILE_ODBC%"
if errorlevel 1 exit /b 19

echo CREATE_USER_DSN
start "" /wait "%ODBC_CONF%" /S /A {CONFIGDSN "%DRIVER%" "DSN=%DSN%|Server=%SERVER%|Database=%DATABASE%|Trusted_Connection=%AUTH%"}
if errorlevel 1 exit /b 20

echo VERIFY_USER_DSN_VALUES
call :expectValue "%PROFILE_ODBC%\ODBC Data Sources" "%DSN%" "%DRIVER%"
if errorlevel 1 exit /b 21
call :expectValue "%PROFILE_ODBC%\%DSN%" "Driver" "%DRIVER_PATH%"
if errorlevel 1 exit /b 21
call :expectValue "%PROFILE_ODBC%\%DSN%" "Server" "%SERVER%"
if errorlevel 1 exit /b 21
call :expectValue "%PROFILE_ODBC%\%DSN%" "Database" "%DATABASE%"
if errorlevel 1 exit /b 21
call :expectValue "%PROFILE_ODBC%\%DSN%" "Trusted_Connection" "%AUTH%"
if errorlevel 1 exit /b 21

echo VERIFY_USER_DSN_CONNECTION
cscript.exe //nologo "%VERIFY%" "%DSN%" "%DATABASE%"
if errorlevel 1 exit /b 22
exit /b 0

:checkAccount
set "TOKEN_ACCOUNT="
set "TOKEN_SID="
set "TOKEN_NAME="
echo WINDOWS_TOKEN
for /f "tokens=1,2 delims=," %%A in ('whoami.exe /user /fo csv /nh') do (
    set "TOKEN_ACCOUNT=%%~A"
    set "TOKEN_SID=%%~B"
)
if not defined TOKEN_ACCOUNT exit /b 1
if not defined TOKEN_SID exit /b 1
for /f "tokens=2 delims=\" %%U in ("%TOKEN_ACCOUNT%") do set "TOKEN_NAME=%%U"
echo Account=%TOKEN_NAME%
if /i not "%TOKEN_NAME%"=="%ACCOUNT_NAME%" exit /b 1
if /i not "%TOKEN_SID:~0,8%"=="S-1-5-21" exit /b 1
reg.exe query "HKU\%TOKEN_SID%" >nul 2>&1
if errorlevel 1 (
    echo Expected Windows user hive is not loaded.
    exit /b 1
)
set "PROFILE_ODBC=HKU\%TOKEN_SID%\SOFTWARE\ODBC\ODBC.INI"
exit /b 0

:refuseExistingDsn
reg.exe query "%~1\ODBC Data Sources" /v "%DSN%" >nul 2>&1
if not errorlevel 1 exit /b 1
reg.exe query "%~1\%DSN%" >nul 2>&1
if not errorlevel 1 exit /b 1
exit /b 0

:expectValue
set "RECORD="
for /f "tokens=*" %%L in ('reg.exe query "%~1" /v "%~2" ^| findstr.exe /l /c:"REG_SZ"') do set "RECORD=%%L"
if not defined RECORD exit /b 1
set "VALUE=%RECORD:*REG_SZ=%"
for /f "tokens=*" %%L in ("%VALUE%") do set "VALUE=%%L"
if /i not "%VALUE%"=="%~3" exit /b 1
echo %~2=%VALUE%
exit /b 0
