SET NOCOUNT ON;
SET XACT_ABORT ON;
SET LOCK_TIMEOUT 5000;

DECLARE @tag varchar(6) = '$(FixtureTag)';
DECLARE @account varchar(20) = 'qmh' + @tag;

IF DB_NAME() <> N'MuOnlineM1LogoutLab' OR @@TRANCOUNT <> 0 OR LEN(@tag) <> 6
   OR @tag COLLATE Latin1_General_BIN2 LIKE '%[^0-9a-f]%'
   OR OBJECT_ID(N'dbo.MEMB_DAILY_STAT') IS NOT NULL
   OR (SELECT COUNT(*) FROM dbo.MEMB_INFO WHERE memb___id = @account AND memb_name = 'sm' + @tag) <> 1
   OR (SELECT COUNT(*) FROM dbo.MEMB_STAT WHERE memb___id = @account AND ConnectStat = 1) <> 1
   OR (SELECT COUNT(*) FROM sys.triggers WHERE parent_id = OBJECT_ID(N'dbo.MEMB_STAT') AND is_disabled = 0) <> 1
   OR NOT EXISTS (
       SELECT 1 FROM sys.triggers WHERE object_id = OBJECT_ID(N'dbo.MEMB_STAT_U', 'TR')
       AND parent_id = OBJECT_ID(N'dbo.MEMB_STAT') AND is_disabled = 0)
   OR NOT EXISTS (
       SELECT 1 FROM sys.sql_modules WHERE object_id = OBJECT_ID(N'dbo.WZ_DISCONNECT_MEMB', 'P')
       AND HASHBYTES('SHA1', CONVERT(varbinary(8000), definition)) = 0xE76BE8AF237D4FF2E76D71D974C997498D87976F)
   OR NOT EXISTS (
       SELECT 1 FROM sys.sql_modules WHERE object_id = OBJECT_ID(N'dbo.MEMB_STAT_U', 'TR')
       AND HASHBYTES('SHA1', CONVERT(varbinary(8000), definition)) = 0x4AEE3FD8B6D97C04E55816E5D33550E84C489D40)
BEGIN
    RAISERROR('Only the attested unmodified lab copy may be repaired.', 16, 1);
    RETURN;
END;

BEGIN TRANSACTION;
CREATE TABLE dbo.MEMB_DAILY_STAT (
    DATA datetime NOT NULL CONSTRAINT PK_MEMB_DAILY_STAT PRIMARY KEY,
    Value int NOT NULL
);

EXEC sys.sp_executesql N'
ALTER TRIGGER dbo.MEMB_STAT_U ON dbo.MEMB_STAT AFTER UPDATE
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @day datetime = DATEADD(day, DATEDIFF(day, 0, GETDATE()), 0);
    DECLARE @online int;
    IF NOT EXISTS (SELECT 1 FROM dbo.MEMB_DAILY_STAT WITH (UPDLOCK, HOLDLOCK) WHERE DATA = @day)
        INSERT dbo.MEMB_DAILY_STAT (DATA, Value) VALUES (@day, 0);
    SELECT @online = COUNT(*) FROM dbo.MEMB_STAT WITH (READUNCOMMITTED) WHERE ConnectStat <> 0;
    UPDATE dbo.MEMB_DAILY_STAT SET Value = @online WHERE DATA = @day AND Value < @online;
END;';
COMMIT TRANSACTION;

SELECT 'CLONE_REPAIR_COMMITTED' AS stage, DB_NAME() AS databaseName, @@TRANCOUNT AS openTransactions;
