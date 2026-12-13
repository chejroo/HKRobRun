# Zdalny dostęp do panelu webowego HK — brief dla asystenta

## Cel
Aplikacja `HK.exe` uruchomiona na drugim komputerze wystawia lokalny panel w przeglądarce
(`http://127.0.0.1:8888`, hasło w ścieżce `/r/<hasło>/`). Panel działa już w sieci lokalnej.
Zadanie: udostępnić go **jednej zaufanej osobie spoza sieci** tak, żeby ta osoba mogła go
oglądać w przeglądarce, bez grzebania w kodzie aplikacji.

## Środowisko
- Zdalny host: `merli@192.168.0.97` (Windows 10 19045). SSH działa, klucz
  `C:\Users\huber\.ssh\id_ed25519`, logowanie bez hasła, wszystko **nieinteraktywnie**.
- Katalog aplikacji: `C:\Users\merli\OneDrive\Pulpit\HK` (start ręczny przez `launch_hk.cmd`).
- Serwer HTTP wstaje tylko, gdy aplikacja działa; nasłuchuje na `0.0.0.0:8888`
  (w aplikacji włączona opcja „Allow LAN”, hasło wymuszone).
- Reguła firewalla `HK WebRadar 8888` (inbound TCP 8888) już istnieje — nie duplikuj.
- Hasło: `%LOCALAPPDATA%\HK\rr\web-radar-access.json`, pole `passwordProtected`,
  szyfrowane DPAPI dla bieżącego użytkownika. Rozszyfrowanie **tylko na tym hoście, jako merli**:
  ```powershell
  Add-Type -AssemblyName System.Security
  $j = Get-Content "$env:LOCALAPPDATA\HK\rr\web-radar-access.json" -Raw | ConvertFrom-Json
  $plain = [Text.Encoding]::UTF8.GetString([Security.Cryptography.ProtectedData]::Unprotect(
      [Convert]::FromBase64String($j.passwordProtected), $null, 'CurrentUser'))
  ```
- Gotowy link budujesz jako `http://<host>:8888/r/<hasło>/`. W repo (na komputerze klienckim)
  jest `tools/remote-webradar-link.ps1`, który przez SSH wykrywa adres LAN hosta i wypisuje gotowy
  link LAN + localhost — możesz go użyć zamiast liczyć ręcznie.
- `curl.exe` i `schtasks.exe` są w `C:\Windows\System32`. W PowerShell `curl` to alias
  `Invoke-WebRequest`, więc w testach wołaj jawnie `cmd /c curl.exe ...`.
- Brak `winget`, `cloudflared`, `tailscale` na hoście — instaluj przez bezpośrednie
  pobranie binarki/MSI.
- **Ważne:** procesy startowane przez SSH giną po zamknięciu sesji. Wszystko, co ma żyć
  dłużej, uruchamiaj przez `schtasks` (wzór niżej), nie przez `Start-Process`.
- Zdalny shell to PowerShell 5.1: **nie ma `&&`**. Najpewniejszy wzorzec: napisz skrypt
  `.ps1` lokalnie, `scp` na hosta do `C:\Users\merli\`, uruchom
  `ssh merli@192.168.0.97 'powershell -NoProfile -ExecutionPolicy Bypass -File C:\Users\merli\x.ps1'`.

## Ścieżka A (domyślna, bez konta i bez routera): Cloudflare quick tunnel
1. Pobierz binarkę na hoście do `%LOCALAPPDATA%\HK\tunnel\cloudflared.exe`:
   `https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-windows-amd64.exe`
   + `Unblock-File`.
2. Utwórz w `%LOCALAPPDATA%\HK\tunnel\` skrypt `tunnel.cmd` (unikasz wtedy walki z zagnieżdżonymi
   cudzysłowami w `schtasks`) i zarejestruj go jako zadanie przy logowaniu:
   ```
   @echo off
   "%LOCALAPPDATA%\HK\tunnel\cloudflared.exe" tunnel --url http://127.0.0.1:8888 --no-autoupdate >> "%LOCALAPPDATA%\HK\tunnel\tunnel.log" 2>&1
   ```
   ```powershell
   schtasks /create /tn HKRadarTunnel /tr "$env:LOCALAPPDATA\HK\tunnel\tunnel.cmd" /sc onlogon /f
   schtasks /run /tn HKRadarTunnel
   ```
   Bez `/ru` i `/rl` (zadanie dla zalogowanego użytkownika, bez potrzeby uprawnień administratora).
3. Odczekaj ~15 s, wyciągnij z logu adres `https://<losowy>.trycloudflare.com`
   (pojawia się w linii „Your quick Tunnel has been created”).
4. Zbuduj pełny link: `<adres>/r/<hasło>/`.

## Ścieżka B (stabilny adres, gdy A nie wystarcza): Tailscale
1. Pobierz i zainstaluj po cichu `https://pkgs.tailscale.com/stable/tailscale-setup-latest.exe`
   (`/quiet`), potem `"C:\Program Files\Tailscale\tailscale.exe" up`.
2. `tailscale up` wypisze URL logowania — **poproś użytkownika o jego otwarcie i autoryzację**,
   sam nie zalogujesz.
3. Po zalogowaniu: `tailscale ip -4` → adres `100.x.x.x`. Link: `http://100.x.x.x:8888/r/<hasło>/`.
   Zero zmian w routerze, działa za CGNAT.

## Ścieżka C (tylko gdy użytkownik chce): przekierowanie portu
Nie zrobisz tego z SSH — przygotuj kroki i przekaż użytkownikowi:
- sprawdź publiczny IP (`Invoke-RestMethod https://api.ipify.org`) i porównaj z WAN na routerze;
  WAN w `10.x` / `172.16-31.x` / `192.168.x` / `100.64-127.x` = CGNAT, przekierowanie nie zadziała;
- w routerze: przekierowanie TCP 8888 → `192.168.0.97:8888`;
- link: `http://<publiczny-ip>:8888/r/<hasło>/` (publiczny IP bywa dynamiczny).

## Kryteria akceptacji
- `cmd /c curl.exe -s -o NUL -w "%{http_code}" http://127.0.0.1:8888/` → `401` (serwer żyje, wymaga hasła).
- Z hasłem: `cmd /c curl.exe -s -c c.txt -L -o NUL -w "%{http_code}" "<link>"` → `200`
  (przekierowanie 302 musi ustawić ciasteczko sesji).
- Strumień SSE: `cmd /c curl.exe -s -b c.txt -N --max-time 3 "<link>/api/stream"` → ramki `data:`.
- Link **LAN** (`http://192.168.0.97:8888/r/<hasło>/`) dalej działa.
- Test z zewnątrz wykonuje użytkownik z telefonu na danych mobilnych (nie Wi-Fi) — poproś o wynik.
- Tunel żyje po zamknięciu sesji SSH (sprawdź po ~2 min) i po restarcie hosta (zadanie `onlogon`).

## Ograniczenia / uwagi
- Nie restartuj aplikacji, jeśli działa. Jeśli musisz: po starcie w GUI trzeba wczytać profil
  (`Settings → Config Profiles → soloaim → Load`) — powiedz o tym użytkownikowi.
  Opcjonalnie: backup `default.json`, potem kopia `soloaim.json` → `default.json`, żeby profil
  wstawał sam.
- Nie zmieniaj kodu źródłowego ani nie przebudowuj `HK.exe`; nie ruszaj `maps/`.
- Nie wystawiaj SSH na świat; nie zmieniaj hasła bez powodu (jeśli zmienisz — odśwież link).
- Hasło w linku jest trwałe między restartami (plik `%LOCALAPPDATA%\HK\rr\web-radar-access.json`
  trzyma hash SHA-256, blob DPAPI i fallback base64). Restart z sesji SSH jest bezpieczny — gorzej,
  gdy DPAPI nie odszyfruje blobu, aplikacja użyje fallbacku, a nie wygeneruje nowego hasła.
  Link działa teraz także bez końcowego `/` (wcześniej dawał `401`).
- `localhost` w linku działa tylko na maszynie z aplikacją; do drugiego komputera podaj LAN albo
  adres publiczny/tunel.
- Tunel quick jest publiczny: kto zna link z hasłem, wejdzie. To akceptowalne; wspomnij o tym.
- Nie zapisuj hasła w repo; w raporcie możesz je podać.
- Tunel działa niezależnie od aplikacji, ale treść zwróci tylko przy uruchomionej aplikacji —
  gdy `HK.exe` nie działa, tunel odpowiada `502`. To nie błąd tunelu.

## Raport końcowy
Podaj: wybraną ścieżkę, wykonane komendy, **gotowy link**, jak tunel zatrzymać
(`schtasks /end /tn HKRadarTunnel`) i usunąć (`/delete` + skasowanie binarki), oraz przypomnienie,
że link `trycloudflare` zmienia się po każdym restarcie tunelu.
