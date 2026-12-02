SET NOCOUNT ON;
SET XACT_ABORT ON;
SET LOCK_TIMEOUT 5000;

DECLARE @root nvarchar(260) = N'C:\MuRetM1DsCapture\M1LogoutSql\';
DECLARE @backup nvarchar(260) = @root + N'MuOnline-before-repair.bak';
DECLARE @data nvarchar(260) = @root + N'MuOnlineM1LogoutLab.mdf';
DECLARE @log nvarchar(260) = @root + N'MuOnlineM1LogoutLab.ldf';
DECLARE @sourceId int = DB_ID(N'MuOnline');
DECLARE @dataName sysname, @logName sysname, @pages bigint;

IF DB_NAME() <> N'master' OR @sourceId IS NULL OR DB_ID(N'MuOnlineM1LogoutLab') IS NOT NULL
   OR DATABASEPROPERTYEX(N'MuOnline', 'Status') <> N'ONLINE'
   OR (SELECT COUNT(*) FROM sys.master_files WHERE database_id = @sourceId) <> 2
BEGIN
    RAISERROR('Expected an online two-file source and an unused lab database name.', 16, 1);
    RETURN;
END;

SELECT @dataName = name FROM sys.master_files WHERE database_id = @sourceId AND type = 0;
SELECT @logName = name FROM sys.master_files WHERE database_id = @sourceId AND type = 1;
SELECT @pages = SUM(CONVERT(bigint, size)) FROM sys.master_files WHERE database_id = @sourceId;

DECLARE @drives TABLE (drive char(1), freeMB int);
INSERT @drives EXEC master.dbo.xp_fixeddrives;
IF @dataName IS NULL OR @logName IS NULL OR @pages IS NULL
   OR NOT EXISTS (SELECT 1 FROM @drives WHERE drive = 'C' AND freeMB >= 512 + 2 * (@pages / 128 + 1))
BEGIN
    RAISERROR('Could not attest the database files and spare disk capacity.', 16, 1);
    RETURN;
END;

SELECT 'SOURCE_OK' AS stage, @pages / 128 + 1 AS reservedMB;
BACKUP DATABASE MuOnline TO DISK = @backup WITH COPY_ONLY, CHECKSUM;
RESTORE VERIFYONLY FROM DISK = @backup WITH CHECKSUM;

DECLARE @restore nvarchar(max) =
    N'RESTORE DATABASE MuOnlineM1LogoutLab FROM DISK = N''' + @backup + N''' WITH CHECKSUM, MOVE N'''
    + REPLACE(@dataName, '''', '''''') + N''' TO N''' + @data + N''', MOVE N'''
    + REPLACE(@logName, '''', '''''') + N''' TO N''' + @log + N''', RECOVERY;';
EXEC (@restore);

IF DATABASEPROPERTYEX(N'MuOnlineM1LogoutLab', 'Status') <> N'ONLINE'
   OR NOT EXISTS (SELECT 1 FROM sys.master_files
                  WHERE database_id = DB_ID(N'MuOnlineM1LogoutLab') AND type = 0 AND physical_name = @data)
   OR NOT EXISTS (SELECT 1 FROM sys.master_files
                  WHERE database_id = DB_ID(N'MuOnlineM1LogoutLab') AND type = 1 AND physical_name = @log)
BEGIN
    RAISERROR('Restore file readback does not match the independent lab paths.', 16, 1);
    RETURN;
END;
SELECT 'VERIFIED_COPY_RESTORED' AS stage;
