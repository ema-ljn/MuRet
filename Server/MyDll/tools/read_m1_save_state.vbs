Option Explicit

Dim tag, label, rx, path, fs, db, sql, rows, output
If WScript.Arguments.Count <> 2 Then WScript.Quit 2
tag = WScript.Arguments(0)
label = WScript.Arguments(1)
Set rx = New RegExp
rx.Pattern = "^[0-9a-f]{6}$"
If Not rx.Test(tag) Then WScript.Quit 2
rx.Pattern = "^[a-z0-9-]{1,24}$"
If Not rx.Test(label) Then WScript.Quit 2

path = "C:\MuRetM1Timing\m1-save-" & label & ".tsv"
Set fs = CreateObject("Scripting.FileSystemObject")
If Not fs.FileExists("C:\MuRetM1Timing\staged.ok") Or fs.FileExists(path) Then WScript.Quit 3

Set db = CreateObject("ADODB.Connection")
db.ConnectionTimeout = 5
db.CommandTimeout = 8
db.Open "Provider=SQLOLEDB;Data Source=(local);Initial Catalog=MuOnline;Integrated Security=SSPI;"
sql = "SET NOCOUNT ON; SET LOCK_TIMEOUT 5000; DECLARE @tag varchar(6)='" & tag & "'; " & _
      "DECLARE @account varchar(10)='qmh'+@tag, @name varchar(10)='qsh'+@tag; " & _
      "DECLARE @save nvarchar(max)=OBJECT_DEFINITION(OBJECT_ID('dbo.MX_SaveCharacter','P')); " & _
      "IF DB_NAME()<>'MuOnline' OR @save IS NULL " & _
      "OR (SELECT COUNT(*) FROM dbo.MEMB_INFO WHERE memb___id=@account AND memb_name='sm'+@tag)<>1 " & _
      "OR (SELECT COUNT(*) FROM dbo.[Character] WHERE Name=@name AND AccountID=@account)<>1 " & _
      "BEGIN RAISERROR('Unknown disposable character or save procedure.',16,1); RETURN; END; " & _
      "SELECT DB_NAME() AS catalog, Name, cLevel, mr_value, pt_score, Leaderpoint, " & _
      "CASE WHEN Couple IS NULL THEN 'NULL' ELSE " & _
      "'HEX:'+CONVERT(varchar(48),CONVERT(varbinary(24),Couple),2) END AS partner, " & _
      "CONVERT(varchar(40),HASHBYTES('SHA1',CONVERT(varbinary(8000),@save)),2) AS procSha1, " & _
      "(SELECT COUNT(*) FROM dbo.MEMB_STAT WHERE memb___id=@account AND ConnectStat=1) AS activeSessions, " & _
      "(SELECT COUNT(*) FROM MuOnlineM1LogoutLab.dbo.MEMB_INFO WHERE memb___id=@account AND memb_name='sm'+@tag) AS cloneAccount, " & _
      "(SELECT COUNT(*) FROM MuOnlineM1LogoutLab.dbo.MEMB_STAT WHERE memb___id=@account AND ConnectStat<>0) AS cloneActive " & _
      "FROM dbo.[Character] WHERE Name=@name AND AccountID=@account;"
Set rows = db.Execute(sql)
If rows.EOF Then WScript.Quit 4

Set output = fs.CreateTextFile(path, False)
output.WriteLine "Catalog" & vbTab & "Fixture" & vbTab & "Level" & vbTab & "Marriage" & vbTab & _
                 "Points" & vbTab & "Leadership" & vbTab & "Partner" & vbTab & "SaveProcedureSHA1" & vbTab & _
                 "ActiveSessions" & vbTab & "CloneAccount" & vbTab & "CloneActive"
output.WriteLine rows("catalog") & vbTab & rows("Name") & vbTab & rows("cLevel") & vbTab & rows("mr_value") & vbTab & _
                 rows("pt_score") & vbTab & rows("Leaderpoint") & vbTab & rows("partner") & vbTab & rows("procSha1") & vbTab & _
                 rows("activeSessions") & vbTab & rows("cloneAccount") & vbTab & rows("cloneActive")
output.Close
rows.Close
db.Close
