param([string]$Remote = 'merli@192.168.0.97', [switch]$Status, [string]$BackupSide, [string]$FlashSide)
# Helper do zdalnego flashowania MAKCU (ESP32-S3) przez SSH z DMA PC.
# Przyklady:
#   .\remote-makcu-status.ps1 -Status
#   .\remote-makcu-status.ps1 -BackupSide left
#   .\remote-makcu-status.ps1 -FlashSide left

$ps = {
  $ports = [System.IO.Ports.SerialPort]::GetPortNames()
  $ports -join ','
  if (-not ($ports -contains 'COM13')) { 'COM13_MISSING' }
}.ToString()

function Invoke-RemotePs([string]$ScriptText) {
  $bytes = [Text.Encoding]::Unicode.GetBytes($ScriptText)
  $b64 = [Convert]::ToBase64String($bytes)
  ssh -o BatchMode=yes $Remote "powershell -NoProfile -EncodedCommand $b64"
}

if ($BackupSide) {
  $binPath = "C:\Share\backup_$BackupSide.bin"
  $logOut  = "C:\Share\bk_${BackupSide}_out.log"
  $logErr  = "C:\Share\bk_${BackupSide}_err.log"
  $launch = "Start-Process -FilePath 'py' -ArgumentList '-m','esptool','--port','COM13','--baud','115200','read-flash','0x0','0x400000','$binPath' -RedirectStandardOutput '$logOut' -RedirectStandardError '$logErr' -WindowStyle Hidden -PassThru | ForEach-Object { 'LAUNCHED_PID:' + `$_.Id }"
  Invoke-RemotePs $launch
  exit
}

Invoke-RemotePs $ps

