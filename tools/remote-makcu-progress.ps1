# Sprawdza postep backupu/flashu na DMA PC (przez SSH, EncodedCommand = zero bolu z cudzyslowami)
param([string]$Remote = 'merli@192.168.0.97')
$check = {
  $py = Get-Process py -ErrorAction SilentlyContinue
  if ($py) { "PY_RUNNING:" + (($py | ForEach-Object Id) -join ',') } else { "PY_IDLE" }
  foreach ($f in 'backup_left.bin','backup_right.bin') {
    $p = "C:\Share\$f"
    if (Test-Path $p) { "${f}: " + (Get-Item $p).Length } else { "${f}: none" }
  }
  foreach ($l in 'bk_left_out.log','bk_left_err.log','bk_right_out.log','bk_right_err.log') {
    $p = "C:\Share\$l"
    if (Test-Path $p) { "--- $l (tail)"; Get-Content $p -Tail 3 }
  }
}.ToString()
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($check))
ssh -o BatchMode=yes $Remote "powershell -NoProfile -EncodedCommand $b64"
