Option Explicit

Dim connection, result, expectedDatabase
If WScript.Arguments.Count <> 2 Then WScript.Quit 2
expectedDatabase = WScript.Arguments(1)

Set connection = CreateObject("ADODB.Connection")
connection.ConnectionTimeout = 5
connection.CommandTimeout = 5
connection.Open "Provider=MSDASQL;DSN=" & WScript.Arguments(0)

Set result = connection.Execute("SELECT DB_NAME(), SYSTEM_USER")
If StrComp(CStr(result.Fields(0).Value), expectedDatabase, vbTextCompare) <> 0 Then
    WScript.Echo "ODBC connected to an unexpected database"
    result.Close
    connection.Close
    WScript.Quit 3
End If
WScript.Echo "ODBC database: " & result.Fields(0).Value
WScript.Echo "SQL principal: " & result.Fields(1).Value
result.Close
connection.Close
