Option Explicit

Dim args, tag, validTag, path, fs, db, sql, rows, receipt, failure
Set args = WScript.Arguments
If args.Count <> 1 Then WScript.Quit 2
tag = args(0)
Set validTag = New RegExp
validTag.Pattern = "^[0-9a-f]{6}$"
If Not validTag.Test(tag) Then WScript.Quit 2

Set fs = CreateObject("Scripting.FileSystemObject")
path = "C:\MuRetM1Timing\guild-join-clone-" & tag & ".tsv"
If Not fs.FileExists("C:\MuRetM1Timing\staged.ok") Or fs.FileExists(path) Then WScript.Quit 3

Set db = CreateObject("ADODB.Connection")
db.ConnectionTimeout = 5
db.CommandTimeout = 10
db.Open "Provider=SQLOLEDB;Data Source=(local);Initial Catalog=MuOnlineM1LogoutLab;Integrated Security=SSPI;"
sql = "SET NOCOUNT ON; SET XACT_ABORT ON; SET LOCK_TIMEOUT 5000; " & _
      "SET TRANSACTION ISOLATION LEVEL SERIALIZABLE; " & _
      "DECLARE @tag varchar(6), @member varchar(10), @control varchar(10), @marker varchar(10), @existing bit; " & _
      "SELECT @tag='" & tag & "',@existing=0; SELECT @member='qmh'+@tag,@control='qml'+@tag,@marker='sm'+@tag; " & _
      "IF DB_NAME()<>'MuOnlineM1LogoutLab' OR OBJECT_ID('dbo.MEMB_DAILY_STAT','U') IS NULL " & _
      "BEGIN RAISERROR('Expected the repaired JoinServer clone.',16,1); RETURN; END; " & _
      "BEGIN TRAN; "

sql = sql & _
      "IF (SELECT COUNT(*) FROM MuOnline.dbo.MEMB_INFO WHERE memb___id IN(@member,@control) AND memb_name=@marker)<>2 " & _
      "OR (SELECT COUNT(*) FROM MuOnline.dbo.[Character] WHERE AccountID IN(@member,@control))<>2 " & _
      "OR (SELECT COUNT(*) FROM MuOnline.dbo.[Character] WHERE AccountID=@member AND Name='qsh'+@tag " & _
      "AND cLevel=300 AND Class=16 AND MapNumber=2)<>1 " & _
      "OR (SELECT COUNT(*) FROM MuOnline.dbo.[Character] WHERE AccountID=@control AND Name='qsl'+@tag " & _
      "AND cLevel=1 AND Class=16 AND MapNumber=0)<>1 " & _
      "OR (SELECT COUNT(*) FROM MuOnline.dbo.GuildMember m JOIN MuOnline.dbo.Guild g ON g.G_Name=m.G_Name " & _
      "WHERE m.Name='qsh'+@tag AND g.G_Master=m.Name AND g.G_Name='qg'+@tag AND DATALENGTH(g.G_Mark)=32)<>1 " & _
      "OR EXISTS(SELECT 1 FROM MuOnline.dbo.GuildMember WHERE Name='qsl'+@tag) " & _
      "BEGIN ROLLBACK; RAISERROR('Guild fixture ancestry differs.',16,1); RETURN; END; "

sql = sql & _
      "IF EXISTS(SELECT 1 FROM dbo.MEMB_STAT WHERE memb___id IN(@member,@control)) " & _
      "BEGIN ROLLBACK; RAISERROR('Clone fixture is not fresh; no session will be reset.',16,1); RETURN; END; " & _
      "IF (SELECT COUNT(*) FROM dbo.MEMB_INFO WHERE memb___id IN(@member,@control) AND memb_name=@marker)=2 " & _
      "AND (SELECT COUNT(*) FROM dbo.MEMB_INFO WHERE memb_name=@marker)=2 " & _
      "AND (SELECT COUNT(*) FROM dbo.VI_CURR_INFO WHERE memb___id IN(@member,@control) " & _
      "AND memb_name=@marker AND Bill_Section=6 AND Surplus_Point=0)=2 SET @existing=1; " & _
      "IF @existing=0 AND (EXISTS(SELECT 1 FROM dbo.MEMB_INFO WHERE memb___id IN(@member,@control) OR memb_name=@marker) " & _
      "OR EXISTS(SELECT 1 FROM dbo.VI_CURR_INFO WHERE memb___id IN(@member,@control))) " & _
      "BEGIN ROLLBACK; RAISERROR('Clone account or billing rows differ; nothing was overwritten.',16,1); RETURN; END; " & _
      "IF @existing=0 BEGIN " & _
      "INSERT dbo.MEMB_INFO(memb___id,memb__pwd,memb_name,sno__numb,mail_chek,bloc_code,ctl1_code) " & _
      "SELECT memb___id,memb__pwd,memb_name,sno__numb,mail_chek,bloc_code,ctl1_code FROM MuOnline.dbo.MEMB_INFO " & _
      "WHERE memb___id IN(@member,@control) AND memb_name=@marker; " & _
      "IF @@ROWCOUNT<>2 BEGIN ROLLBACK; RAISERROR('Unexpected clone account count.',16,1); RETURN; END; " & _
      "INSERT dbo.VI_CURR_INFO(memb___id,memb_name,memb_guid,sno__numb,chek_code,Bill_Section,Surplus_Point) " & _
      "SELECT memb___id,memb_name,memb_guid,sno__numb,mail_chek,6,0 FROM dbo.MEMB_INFO " & _
      "WHERE memb___id IN(@member,@control) AND memb_name=@marker; " & _
      "IF @@ROWCOUNT<>2 BEGIN ROLLBACK; RAISERROR('Unexpected clone billing count.',16,1); RETURN; END; END; COMMIT; "

sql = sql & _
      "SELECT a.memb___id AS AccountID, " & _
      "(SELECT COUNT(*) FROM MuOnline.dbo.MEMB_STAT s WHERE s.memb___id=a.memb___id COLLATE Chinese_PRC_CS_AS " & _
      "AND s.ConnectStat=1) AS ActiveLogins, " & _
      "(SELECT COUNT(*) FROM dbo.MEMB_STAT s WHERE s.memb___id=a.memb___id COLLATE Chinese_PRC_CS_AS) AS CloneSessionRows, " & _
      "CAST(@existing AS int) AS ExistingRows " & _
      "FROM dbo.MEMB_INFO a WHERE a.memb___id IN(@member,@control) ORDER BY a.memb___id;"
On Error Resume Next
Set rows = db.Execute(sql)
failure = Err.Description
On Error GoTo 0
If Len(failure) > 0 Then
    Set receipt = fs.OpenTextFile(path & ".error", 8, True)
    receipt.WriteLine failure
    receipt.Close
    WScript.Quit 4
End If

Set receipt = fs.CreateTextFile(path, False)
receipt.WriteLine "Account" & vbTab & "ActiveLogins" & vbTab & "CloneSessionRows" & vbTab & "ExistingRows"
Do Until rows.EOF
    receipt.WriteLine rows("AccountID") & vbTab & rows("ActiveLogins") & vbTab & rows("CloneSessionRows") & _
                      vbTab & CInt(rows("ExistingRows"))
    rows.MoveNext
Loop
receipt.Close
rows.Close
db.Close
