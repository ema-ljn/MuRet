@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "ROOT=C:\MuRetM1WndProc"
set "LOG=%ROOT%\odbc-user-preflight.log"
set "ODBC=HKCU\SOFTWARE\ODBC\ODBC.INI"
set "DSN=MuOnline"

if not exist "%ROOT%\staged.ok" exit /b 10
if exist "%LOG%" exit /b 11
findstr.exe /x /c:"STAGED_NEW_COPY_NO_START" "%ROOT%\staged.ok" >nul
if errorlevel 1 exit /b 12
call :probe > "%LOG%" 2>&1
exit /b %ERRORLEVEL%

:probe
set "STATUS=0"
echo USER_DSN_REGISTRATION
reg.exe query "%ODBC%\ODBC Data Sources" /v "%DSN%"
if errorlevel 1 set "STATUS=13"
echo USER_DSN_PROPERTIES
for %%V in (Driver Server Database Trusted_Connection) do (
    reg.exe query "%ODBC%\%DSN%" /v %%V
    if errorlevel 1 set "STATUS=14"
)
echo USER_DSN_PROBE_EXIT=%STATUS%
exit /b %STATUS%
