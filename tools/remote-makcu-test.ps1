# Serwer web radar — pelny verbose probe + inspekcja pliku dostepu
param([string]$Remote = 'merli@192.168.0.97', [string]$Url = 'http://127.0.0.1:8888/')
$inner = @'
'=== ACCESS FILE ==='
$p = "$env:LOCALAPPDATA\HK\rr\web-radar-access.json"
if (Test-Path $p) {
  Get-Item $p | Select-Object FullName, Length, LastWriteTime | Format-List | Out-String -Width 200
  Get-Content $p -Raw
} else { 'BRAK: ' + $p }
'=== CURL VERBOSE ==='
$v = & curl.exe -sv --max-time 6 -o "$env:TEMP\hk_body.out" URLPLACEHOLDER 2>&1
$v | Select-Object -First 40
'exit: ' + $LASTEXITCODE
'=== BODY head ==='
if (Test-Path "$env:TEMP\hk_body.out") {
  $b = Get-Content "$env:TEMP\hk_body.out" -Raw -Encoding Byte -TotalCount 64 -ErrorAction SilentlyContinue
  $fs = [System.IO.File]::OpenRead("$env:TEMP\hk_body.out")
  $buf = New-Object byte[] 96
  $n = $fs.Read($buf, 0, 96); $fs.Close()
  'bodyBytes: ' + $n
  [Text.Encoding]::UTF8.GetString($buf, 0, [Math]::Max(0, $n - 0))
}
'=== DIAG LOG (WebRadar/diag) ==='
$d = 'C:\Users\merli\OneDrive\Pulpit\HK\hk-diag.log'
if (Test-Path $d) {
  Get-Content $d -Tail 30
} else {
  'brak hk-diag.log, szukam...'
  Get-ChildItem 'C:\Users\merli\OneDrive\Pulpit\HK' -Filter '*.log' -ErrorAction SilentlyContinue | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize
  Get-ChildItem 'C:\Users\merli\OneDrive\Pulpit' -Directory -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name
}
'@.Replace('URLPLACEHOLDER', $Url)
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes $Remote "powershell -NoProfile -EncodedCommand $b64"
































