Option Explicit

Dim tag, receipt, validTag, fs, db, sql, rows, output
If WScript.Arguments.Count <> 1 Then WScript.Quit 2
tag = WScript.Arguments(0)
Set validTag = New RegExp
validTag.Pattern = "^[0-9a-f]{6}$"
If Not validTag.Test(tag) Then WScript.Quit 2

Set fs = CreateObject("Scripting.FileSystemObject")
receipt = "C:\MuRetM1Timing\guild-persistence-" & tag & ".tsv"
If fs.FileExists(receipt) Then WScript.Quit 3

Set db = CreateObject("ADODB.Connection")
db.ConnectionTimeout = 5
db.CommandTimeout = 8
db.Open "Provider=SQLOLEDB;Data Source=(local);Initial Catalog=MuOnline;Integrated Security=SSPI;"
sql = "SET NOCOUNT ON; DECLARE @tag varchar(6); SET @tag='" & tag & "'; " & _
      "IF DB_NAME()<>'MuOnline' OR (SELECT COUNT(*) FROM dbo.MEMB_INFO " & _
      "WHERE memb___id IN('qmh'+@tag,'qml'+@tag) AND memb_name='sm'+@tag)<>2 " & _
      "BEGIN RAISERROR('Fixture marker differs',16,1); RETURN; END; " & _
      "SELECT c.Name AS CharacterName, ISNULL(gm.G_Name,'') AS MemberGuild, " & _
      "ISNULL(g.G_Master,'') AS GuildMaster, ISNULL(DATALENGTH(g.G_Mark),0) AS CrestLength, " & _
      "ISNULL(master.dbo.fn_varbintohexstr(g.G_Mark),'') AS Crest, " & _
      "(SELECT COUNT(*) FROM dbo.MEMB_STAT ms WHERE ms.memb___id=c.AccountID AND ms.ConnectStat=1) AS ActiveLogins " & _
      "FROM dbo.[Character] c LEFT JOIN dbo.GuildMember gm ON c.Name=gm.Name " & _
      "LEFT JOIN dbo.Guild g ON gm.G_Name=g.G_Name " & _
      "WHERE (c.AccountID='qmh'+@tag AND c.Name='qsh'+@tag) OR " & _
      "(c.AccountID='qml'+@tag AND c.Name='qsl'+@tag) ORDER BY c.Name;"
Set rows = db.Execute(sql)

Set output = fs.CreateTextFile(receipt, False)
output.WriteLine "Character" & vbTab & "Guild" & vbTab & "Master" & vbTab & "CrestBytes" & _
                 vbTab & "CrestHex" & vbTab & "ActiveLogins"
Do Until rows.EOF
    output.WriteLine rows("CharacterName") & vbTab & rows("MemberGuild") & vbTab & rows("GuildMaster") & _
                     vbTab & rows("CrestLength") & vbTab & rows("Crest") & vbTab & rows("ActiveLogins")
    rows.MoveNext
Loop
output.Close
rows.Close
db.Close
