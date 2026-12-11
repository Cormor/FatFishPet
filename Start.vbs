Option Explicit
Dim fs, sh, source, runtime, pakPath, args, i, isCscript
Set fs = CreateObject("Scripting.FileSystemObject")
Set sh = CreateObject("WScript.Shell")
source = fs.GetParentFolderName(WScript.ScriptFullName)
isCscript = (InStr(1, LCase(WScript.FullName), "cscript.exe") > 0)

Sub FailExit(msg)
  If isCscript Then
    WScript.StdErr.WriteLine msg
  Else
    MsgBox msg, 48, "FatFishPet"
  End If
  WScript.Quit 1
End Sub

runtime = fs.BuildPath(source, "runtime\FatFishPet.exe")
If Not fs.FileExists(runtime) Then
  FailExit "Missing native binary: " & runtime & vbCrLf & "Build with tools\build_native.bat or download the Release zip from GitHub Releases."
End If

pakPath = fs.BuildPath(source, "assets\fatfish.pak")
If Not fs.FileExists(pakPath) Then
  FailExit "Missing animation container: " & pakPath & vbCrLf & "Download assets\fatfish.pak from GitHub Releases (or rebuild via tools\build_compact_pak.py) and place it under assets\."
End If

args = ""
For i = 0 To WScript.Arguments.Count - 1
  args = args & " " & Chr(34) & WScript.Arguments(i) & Chr(34)
Next
sh.Run Chr(34) & runtime & Chr(34) & args, 1, False
