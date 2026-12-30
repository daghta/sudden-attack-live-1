# Reads an INI file the same way GameServer does: Dispatcher/Console/Provider.cpp
# calls GetPrivateProfileString("SERVER", key, ...) for Config.ini and
# GetPrivateProfileString(section, key, ...) for Table.ini. This prints what the
# server would actually receive, so a value the Windows profile API truncates
# shows up here instead of silently breaking the connection string.
param(
    [Parameter(Mandatory = $true)][string]$IniPath,
    [string]$Section = 'SERVER',
    [string[]]$Keys,
    [string]$RequirePattern = ''
)

Add-Type -Namespace Ini -Name Api -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet=System.Runtime.InteropServices.CharSet.Ansi)]
public static extern uint GetPrivateProfileString(string section, string key, string def, System.Text.StringBuilder ret, uint size, string path);
'@

if (-not (Test-Path $IniPath)) { throw "no such file: $IniPath" }

if (-not $Keys) {
    $Keys = @('IP', 'Port', 'DB_Conn', 'DB_ConnCount', 'GamehiLogin', 'NetmarbleLogin', 'RankTick', 'ChannelCount', 'ChannelMaxUser00', 'ChannelMaxUser09', 'RECORD_FAIL_PATH', 'CHATTING_PATH')
}

$exitCode = 0
foreach ($key in $Keys) {
    $sb = New-Object System.Text.StringBuilder 2048
    $n = [Ini.Api]::GetPrivateProfileString($Section, $key, '', $sb, 2048, $IniPath)
    $value = $sb.ToString()
    Write-Host ("[{0}] {1,-16} [{2,4} chars] {3}" -f $Section, $key, $n, $value)
}

if ($RequirePattern) {
    $sb = New-Object System.Text.StringBuilder 2048
    [void][Ini.Api]::GetPrivateProfileString($Section, 'DB_Conn', '', $sb, 2048, $IniPath)
    $conn = $sb.ToString()
    if ($conn -notmatch $RequirePattern) {
        Write-Host "value did not read back with $RequirePattern intact"
        $exitCode = 1
    }
}
exit $exitCode
