SET NOCOUNT ON;
SET LOCK_TIMEOUT 5000;
SET LANGUAGE Spanish;

DECLARE @tag varchar(6) = '$(FixtureTag)';
DECLARE @account varchar(20) = 'qmh' + @tag;
DECLARE @day datetime = DATEADD(day, DATEDIFF(day, 0, GETDATE()), 0);
DECLARE @started datetime = GETDATE();
DECLARE @peak int, @state int, @closedAt datetime;
DECLARE @currentOnline int, @expectedPeak int;

IF DB_NAME() <> N'MuOnlineM1LogoutLab' OR @@TRANCOUNT <> 0 OR LEN(@tag) <> 6
   OR @tag COLLATE Latin1_General_BIN2 LIKE '%[^0-9a-f]%'
   OR OBJECT_ID(N'dbo.MEMB_DAILY_STAT', 'U') IS NULL
   OR OBJECT_ID(N'MuOnline.dbo.MEMB_DAILY_STAT') IS NOT NULL
   OR (SELECT COUNT(*) FROM dbo.MEMB_INFO WHERE memb___id = @account AND memb_name = 'sm' + @tag) <> 1
   OR (SELECT COUNT(*) FROM dbo.MEMB_STAT WHERE memb___id = @account AND ConnectStat = 1) <> 1
   OR NOT EXISTS (
       SELECT 1 FROM MuOnline.sys.sql_modules
       WHERE object_id = OBJECT_ID(N'MuOnline.dbo.MEMB_STAT_U', 'TR')
       AND HASHBYTES('SHA1', CONVERT(varbinary(8000), definition)) = 0x4AEE3FD8B6D97C04E55816E5D33550E84C489D40)
   OR NOT EXISTS (
       SELECT 1 FROM sys.sql_modules WHERE object_id = OBJECT_ID(N'dbo.WZ_DISCONNECT_MEMB', 'P')
       AND HASHBYTES('SHA1', CONVERT(varbinary(8000), definition)) = 0xE76BE8AF237D4FF2E76D71D974C997498D87976F)
BEGIN
    RAISERROR('Readback requires the repaired copy, original live trigger, and one stale fixture session.', 16, 1);
    RETURN;
END;

SET DATEFORMAT dmy;
EXEC dbo.WZ_DISCONNECT_MEMB @uid = @account;
SELECT @state = ConnectStat, @closedAt = DisConnectTM FROM dbo.MEMB_STAT WHERE memb___id = @account;
SELECT @currentOnline = COUNT(*) FROM dbo.MEMB_STAT WHERE ConnectStat <> 0;
SELECT @peak = Value FROM dbo.MEMB_DAILY_STAT WHERE DATA = @day;
IF @state <> 0 OR @state IS NULL OR @closedAt IS NULL OR @closedAt < @started
   OR @peak IS NULL OR @peak <> @currentOnline OR @@TRANCOUNT <> 0
BEGIN
    RAISERROR('First disconnect did not commit with the expected daily peak creation.', 16, 1);
    RETURN;
END;
SELECT 'STALE_TO_CLOSED' AS stage, 'dmy' AS dateFormat, 1 AS beforeState, @state AS afterState,
       1 AS updatedTimestamp, @peak AS dailyPeak, @@TRANCOUNT AS openTransactions;

DECLARE @caseId int = 1, @format varchar(3);
WHILE @caseId <= 2
BEGIN
    SET @format = CASE @caseId WHEN 1 THEN 'dmy' ELSE 'mdy' END;
    SET DATEFORMAT @format;
    EXEC dbo.WZ_CONNECT_MEMB @uid = @account, @server = 'M1 logout lab', @uip = '127.0.0.1';
    SELECT @state = ConnectStat FROM dbo.MEMB_STAT WHERE memb___id = @account;
    SELECT @expectedPeak = COUNT(*) FROM dbo.MEMB_STAT WHERE ConnectStat <> 0;
    SELECT @peak = Value FROM dbo.MEMB_DAILY_STAT WHERE DATA = @day;
    IF @state <> 1 OR @state IS NULL OR @peak <> @expectedPeak OR @peak IS NULL OR @@TRANCOUNT <> 0
    BEGIN
        RAISERROR('Login did not commit with the expected daily peak.', 16, 1);
        RETURN;
    END;

    SET @started = GETDATE();
    EXEC dbo.WZ_DISCONNECT_MEMB @uid = @account;
    SELECT @state = ConnectStat, @closedAt = DisConnectTM FROM dbo.MEMB_STAT WHERE memb___id = @account;
    SELECT @peak = Value FROM dbo.MEMB_DAILY_STAT WHERE DATA = @day;
    IF @state <> 0 OR @state IS NULL OR @closedAt IS NULL OR @closedAt < @started OR @peak IS NULL
       OR @peak <> @expectedPeak OR (SELECT COUNT(*) FROM dbo.MEMB_DAILY_STAT WHERE DATA = @day) <> 1
       OR @@TRANCOUNT <> 0
    BEGIN
        RAISERROR('Logout failed to commit or incorrectly lowered the daily peak.', 16, 1);
        RETURN;
    END;
    SELECT 'CONNECT_TO_CLOSED' AS stage, @format AS dateFormat, 1 AS beforeState, @state AS afterState,
           1 AS updatedTimestamp, @peak AS dailyPeak, @@TRANCOUNT AS openTransactions;
    SET @caseId = @caseId + 1;
END;

SELECT 'ACTIVE_TRIGGER_UNCHANGED' AS stage;
