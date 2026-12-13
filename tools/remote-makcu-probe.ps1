# Dezaktywacja DPAPI: odkoduj haslo web radara + policz SHA256 + zbuduj link
param([string]$Remote = 'merli@192.168.0.97', [switch]$Probe)
$inner = @'
Add-Type -AssemblyName System.Security
$p = "$env:LOCALAPPDATA\HK\rr\web-radar-access.json"
$j = Get-Content $p -Raw | ConvertFrom-Json
$blob = [Convert]::FromBase64String($j.passwordProtected)
$plain = [Text.Encoding]::UTF8.GetString([System.Security.Cryptography.ProtectedData]::Unprotect($blob, $null, 'CurrentUser'))
$sha = [System.BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($plain))).Replace('-','').ToLower()
'STORED  : ' + $j.passwordSha256
'PLAINPWD: ' + $plain
'HASHED  : ' + $sha
'MATCH   : ' + ($sha -eq $j.passwordSha256)
'REQPASS : ' + $j.requirePassword
'=== EVENT LOG: bledy HK/APM ==='
Get-WinEvent -FilterHashtable @{LogName='Application'; Level=1,2,3; StartTime=(Get-Date).AddHours(-2)} -MaxEvents 30 -ErrorAction SilentlyContinue |
  Where-Object { $_.Message -match 'HK|Application Error|.NET|Faulting' } |
  Select-Object TimeCreated, Id, ProviderName, @{n='Msg';e={($_.Message -split "`n")[0..4] -join ' | '}} |
  Format-List | Out-String -Width 220
'=== LATENCJE: sukces vs drop ==='
$link = "http://127.0.0.1:8888/r/$plain/"
$times = @{}
1..40 | ForEach-Object {
  $stats = & curl.exe -s -o NUL -w '%{http_code} %{time_total}' --max-time 5 $link
  $parts = $stats -split ' '
  $code = $parts[0]; $t = [double]$parts[1]
  $key = if ($code -eq '302') {'OK'} else {"DROP-$code"}
  if (-not $times.ContainsKey($key)) { $times[$key] = @() }
  $times[$key] += $t
}
$times.GetEnumerator() | ForEach-Object {
  $arr = $_.Value | Sort-Object
  '{0}: n={1} min={2:F3}s med={3:F3}s max={4:F3}s' -f $_.Key, $arr.Count, $arr[0], $arr[[int]($arr.Count/2)], $arr[-1]
}
'=== HK PROCESS RESOURCES ==='
$p = Get-Process -Id 13004 -ErrorAction SilentlyContinue
if ($p) {
  'Threads      : ' + $p.Threads.Count
  'Handles      : ' + $p.HandleCount
  'AffinityMask : ' + $p.ProcessorAffinity
  'PriorityClass: ' + $p.PriorityClass
  'WorkingSet MB: ' + [int]($p.WorkingSet64/1MB)
  'PrivateMem MB: ' + [int]($p.PrivateMemorySize64/1MB)
  'GCTotalProcs : ' + $env:NUMBER_OF_PROCESSORS
}
'=== JOB OBIEKT? ==='
'@
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes $Remote "powershell -NoProfile -EncodedCommand $b64"
