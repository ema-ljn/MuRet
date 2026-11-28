SET NOCOUNT ON;
SET DEADLOCK_PRIORITY LOW;
SET LOCK_TIMEOUT 5000;
SET LANGUAGE Spanish;

DECLARE @tag varchar(6) = '$(FixtureTag)';
DECLARE @account varchar(20) = 'qmh' + @tag;
DECLARE @error int, @module sysname, @expected int;
DECLARE @lastClose datetime;
DECLARE @cases TABLE (caseId int PRIMARY KEY, dateFormat varchar(3), errorNumber int);
INSERT @cases VALUES (1, 'dmy', 242), (2, 'mdy', 208);

IF DB_NAME() <> N'MuOnlineM1LogoutLab' OR @@TRANCOUNT <> 0 OR LEN(@tag) <> 6
   OR @tag COLLATE Latin1_General_BIN2 LIKE '%[^0-9a-f]%'
   OR OBJECT_ID(N'dbo.MEMB_DAILY_STAT') IS NOT NULL
   OR (SELECT COUNT(*) FROM dbo.MEMB_INFO WHERE memb___id = @account AND memb_name = 'sm' + @tag) <> 1
   OR (SELECT COUNT(*) FROM dbo.MEMB_STAT WHERE memb___id = @account AND ConnectStat = 1) <> 1
   OR NOT EXISTS (
       SELECT 1 FROM sys.sql_modules WHERE object_id = OBJECT_ID(N'dbo.WZ_DISCONNECT_MEMB', 'P')
       AND HASHBYTES('SHA1', CONVERT(varbinary(8000), definition)) = 0xE76BE8AF237D4FF2E76D71D974C997498D87976F)
   OR NOT EXISTS (
       SELECT 1 FROM sys.sql_modules WHERE object_id = OBJECT_ID(N'dbo.MEMB_STAT_U', 'TR')
       AND HASHBYTES('SHA1', CONVERT(varbinary(8000), definition)) = 0x4AEE3FD8B6D97C04E55816E5D33550E84C489D40)
BEGIN
    RAISERROR('Expected the unmodified lab copy and exactly one stale fixture session.', 16, 1);
    RETURN;
END;

SELECT @lastClose = DisConnectTM FROM dbo.MEMB_STAT WHERE memb___id = @account;
DECLARE @caseId int = 1, @format varchar(3);
WHILE @caseId <= 2
BEGIN
    SELECT @format = dateFormat, @expected = errorNumber FROM @cases WHERE caseId = @caseId;
    IF @format = 'dmy' AND DAY(GETDATE()) <= 12 SET @expected = 208;
    SET DATEFORMAT @format;
    SET @error = NULL;
    SET @module = NULL;
    BEGIN TRY
        BEGIN TRANSACTION;
        EXEC dbo.WZ_DISCONNECT_MEMB @uid = @account;
    END TRY
    BEGIN CATCH
        SELECT @error = ERROR_NUMBER(), @module = ERROR_PROCEDURE();
    END CATCH;
    IF XACT_STATE() <> 0 ROLLBACK TRANSACTION;
    IF ISNULL(@error, 0) <> @expected OR ISNULL(@module, '') <> 'MEMB_STAT_U' OR @@TRANCOUNT <> 0
       OR (SELECT COUNT(*) FROM dbo.MEMB_STAT WHERE memb___id = @account AND ConnectStat = 1
           AND (DisConnectTM = @lastClose OR DisConnectTM IS NULL AND @lastClose IS NULL)) <> 1
    BEGIN
        RAISERROR('Baseline procedure did not preserve the stale row with the expected trigger failure.', 16, 1);
        RETURN;
    END;
    SELECT 'EXPECTED_FAILURE' AS stage, @format AS dateFormat, @error AS errorNumber, @module AS sqlModule;
    SET @caseId = @caseId + 1;
END;
