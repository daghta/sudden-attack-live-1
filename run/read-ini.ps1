# Reads an INI file the same way GameServer does: Dispatcher/Console/Provider.cpp
# calls GetPrivateProfileString("SERVER", key, ...). This prints what the server
# would actually receive, so a value that the Windows profile API truncates shows
# up here instead of silently breaking the connection string.
param(
    [Parameter(Mandatory = $true)][string]$IniPath,
    [string]$Section = 'SERVER'
)

Add-Type -Namespace Ini -Name Api -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet=System.Runtime.InteropServices.CharSet.Ansi)]
public static extern uint GetPrivateProfileString(string section, string key, string def, System.Text.StringBuilder ret, uint size, string path);
'@

if (-not (Test-Path $IniPath)) { throw "no such file: $IniPath" }

$keys = @('IP', 'Port', 'DB_Conn', 'DB_ConnCount', 'GamehiLogin', 'NetmarbleLogin', 'RankTick', 'ChannelCount', 'ChannelMaxUser00', 'RECORD_FAIL_PATH', 'CHATTING_PATH')
$exitCode = 0
foreach ($key in $keys) {
    $sb = New-Object System.Text.StringBuilder 2048
    $n = [Ini.Api]::GetPrivateProfileString($Section, $key, '', $sb, 2048, $IniPath)
    $value = $sb.ToString()
    Write-Host ("{0,-16} [{1,4} chars] {2}" -f $key, $n, $value)
}

$sb = New-Object System.Text.StringBuilder 2048
[void][Ini.Api]::GetPrivateProfileString($Section, 'DB_Conn', '', $sb, 2048, $IniPath)
$conn = $sb.ToString()
if ($conn -notmatch 'Initial Catalog=LOW_DB') {
    Write-Host "DB_Conn did not read back with its database name intact"
    $exitCode = 1
}
if ($conn -notmatch 'Password=') {
    Write-Host "DB_Conn did not read back with its password segment intact"
    $exitCode = 1
}
exit $exitCode
