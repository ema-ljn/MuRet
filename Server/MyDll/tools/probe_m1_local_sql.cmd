@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "ROOT=C:\MuRetM1WndProc"
set "LOG=%ROOT%\sql-local-preflight.log"
set "SQL=C:\Archivos de programa\Microsoft SQL Server\100\Tools\Binn\SQLCMD.EXE"

if not exist "%ROOT%\staged.ok" exit /b 10
if exist "%LOG%" exit /b 11
if not exist "%SQL%" exit /b 12
call :probe > "%LOG%" 2>&1
exit /b %ERRORLEVEL%

:probe
echo SYSTEM_ODBC_SOURCES
reg.exe query "HKLM\SOFTWARE\ODBC\ODBC.INI\ODBC Data Sources"
echo LOCAL_SQL_DATABASE
"%SQL%" -S "lpc:." -E -d master -l 5 -b -Q "SET NOCOUNT ON; SELECT name,state_desc FROM sys.databases WHERE name=N'MuOnline';"
if errorlevel 1 exit /b 13
echo CITYSET_CATALOG
"%SQL%" -S "lpc:." -E -d MuOnline -l 5 -b -Q "SET NOCOUNT ON; SELECT column_id,name,TYPE_NAME(user_type_id) AS sql_type,max_length,is_nullable,OBJECT_DEFINITION(default_object_id) AS default_sql FROM sys.columns WHERE object_id=OBJECT_ID(N'dbo.CitySet') ORDER BY column_id; SELECT COUNT_BIG(*) AS city_rows FROM dbo.CitySet;"
if errorlevel 1 exit /b 14
exit /b 0
