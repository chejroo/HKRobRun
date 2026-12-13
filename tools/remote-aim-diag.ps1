# Ostatnie 60 linii [Aim]/[AimSkip] z diag na DMA PC
$inner = @'
$log = 'C:\Users\merli\OneDrive\Pulpit\HK\hk-diag.log'
Select-String -Path $log -SimpleMatch '[AimSkip]','[Aim]' | Select-Object -Last 60 | ForEach-Object { $_.Line }
'@.Trim()
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes merli@192.168.0.97 "powershell -NoProfile -EncodedCommand $b64"
