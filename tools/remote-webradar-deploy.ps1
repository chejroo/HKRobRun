# Jednorazowy deploy v2 (breadcrumbs) + diag/webprobe
$inner = @'
$dir = 'C:\Users\merli\OneDrive\Pulpit\HK'
'--- kill'
Get-Process -Name HK -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 2
'--- rotacja binarek'
Remove-Item (Join-Path $dir 'HK.prev.exe') -Force -ErrorAction SilentlyContinue
if (Test-Path (Join-Path $dir 'HK.exe')) { Rename-Item (Join-Path $dir 'HK.exe') 'HK.prev.exe' -Force }
if (Test-Path (Join-Path $dir 'HK.new.exe')) { Rename-Item (Join-Path $dir 'HK.new.exe') 'HK.exe' -Force }
Get-ChildItem $dir -Filter 'HK*.exe' | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String -Width 160
'--- launch'
schtasks /Create /TN HKLaunch /TR (Join-Path $dir 'launch_hk.cmd') /SC ONCE /ST 23:59 /F /IT | Out-Null
schtasks /Run /TN HKLaunch | Out-Null
Start-Sleep -Seconds 7
schtasks /Delete /TN HKLaunch /F | Out-Null
Get-Process -Name HK -ErrorAction SilentlyContinue | Select-Object Id, StartTime | Format-Table -AutoSize | Out-String -Width 120
'--- netstat 8888'
netstat -ano | Select-String ':8888' | Select-Object -First 6
'--- [WebRadar] w diag (ostatnie)'
Select-String -Path (Join-Path $dir 'hk-diag.log') -Pattern '\[WebRadar\]' | Select-Object -Last 10 | ForEach-Object { $_.Line }
'@.Trim()
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes merli@192.168.0.97 "powershell -NoProfile -EncodedCommand $b64"

