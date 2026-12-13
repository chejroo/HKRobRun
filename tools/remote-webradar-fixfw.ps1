# Diag web radar po resecie: log + sonda self (loopback + LAN)
$inner = @'
$log = 'C:\Users\merli\OneDrive\Pulpit\HK\hk-diag.log'
'--- [WebRadar] log:'
Select-String -Path $log -SimpleMatch '[WebRadar]' | Select-Object -Last 12 | ForEach-Object { $_.Line }
'--- selftest loopback:'
& curl.exe -s -o NUL -w "lo: HTTP %{http_code} t=%{time_total}`n" --max-time 5 'http://127.0.0.1:8888/'
'--- selftest LAN (sciezka telefonu):'
& curl.exe -s -o NUL -w "lan: HTTP %{http_code} t=%{time_total}`n" --max-time 5 'http://192.168.0.97:8888/'
'--- access file:'
Get-Content "$env:LOCALAPPDATA\HK\rr\web-radar-access.json" -Raw
'@
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes merli@192.168.0.97 "powershell -NoProfile -EncodedCommand $b64"

$inner = @'
Set-NetFirewallRule -DisplayName 'HK WebRadar 8888' -Profile Any
Get-NetFirewallRule -DisplayName 'HK WebRadar 8888' | Select-Object DisplayName, Enabled, Profile, Action | Format-Table -AutoSize | Out-String -Width 160
'--- quick selftest z LAN IP:'
& curl.exe -s -o NUL -w "self-lan: HTTP %{http_code} time=%{time_total}`n" --max-time 5 "http://192.168.0.97:8888/"
'--- netstat (koszyk):'
netstat -ano | Select-String '0.0.0.0:8888' 
'@
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes merli@192.168.0.97 "powershell -NoProfile -EncodedCommand $b64"
