# Dekoduje AKTUALNE haslo web radara (DPAPI) i podaje gotowy link (LAN + localhost).
# Link 192.168.x.x dziala tylko dla osob w TEJ SAMEJ sieci - dla kogos z internetu
# potrzebny port forward na publiczne IP albo tunel/VPN (patrz README, Web Radar).
$inner = @'
Add-Type -AssemblyName System.Security
$p = "$env:LOCALAPPDATA\HK\rr\web-radar-access.json"
$j = Get-Content $p -Raw | ConvertFrom-Json
$blob = [Convert]::FromBase64String($j.passwordProtected)
$plain = [Text.Encoding]::UTF8.GetString([System.Security.Cryptography.ProtectedData]::Unprotect($blob, $null, 'CurrentUser'))
$sha = [System.BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($plain))).Replace('-','').ToLower()
'MATCH   : ' + ($sha -eq $j.passwordSha256)
$lan = Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue |
    Where-Object { $_.IPAddress -notmatch '^(127\.|169\.254\.)' } |
    Select-Object -First 1 -ExpandProperty IPAddress
if ($lan) { 'LAN LINK: http://' + $lan + ':8888/r/' + $plain + '/' } else { 'LAN LINK: (brak adresu LAN)' }
'LOCAL   : http://localhost:8888/r/' + $plain + '/'
''
'Ta sama siec (Wi-Fi/LAN): uzyj LAN LINK.'
'Z internetu: port forward TCP 8888 na ten PC albo tunel (Tailscale/Cloudflare).'
'CGNAT (brak publicznego IP) sprawdzisz porownujac WAN IP routera z whatismyip.'
'@.Trim()
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes merli@192.168.0.97 "powershell -NoProfile -EncodedCommand $b64"
