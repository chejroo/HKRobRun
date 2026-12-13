# Zdalny dostęp SSH — DRUGI KOMP

## Konfiguracja (ustawiona 2026-12-11)
- **Cel:** `merli@192.168.0.97` (host: DESKTOP-C42COKG, Windows 10, build 19045)
- **Sprzęt:** i7-8700K, 16 GB RAM
- **Serwer SSH:** OpenSSH Server działa i ma autostart (`Set-Service sshd -StartupType Automatic`)
- **Firewall:** port 22/TCP otwarty (profil Private)
- **Klucz SSH (lokalnie):** `C:\Users\huber\.ssh\id_ed25519` (+ `.pub`) — ed25519, bez hasła
- **Klucz zautoryzowany na celu:** zarówno `%USERPROFILE%\.ssh\authorized_keys` użytkownika merli, JAK i `C:\ProgramData\ssh\administrators_authorized_keys` (bo Windows OpenSSH dla kont z grupy Administratorów czyta TYLKO ten drugi plik!)

## Jak używać
Logowanie bez hasła działa. Przykład:
```powershell
ssh merli@192.168.0.97 whoami                 # => desktop-c42cokg\merli
ssh merli@192.168.0.97 'cmd /c "dir C:\ & hostname"'
```

### Pułapki
- **Escapowanie:** local-shell to PowerShell, remote domyślnie też cmd/powershell. `&` w cudzysłowach zdalnych trzeba owijać: `ssh host 'cmd /c "a & b"'`.
- **Nieinteraktywnie:** żadnych komend pytających o hasło/input (sudo/UAC nie zadziała interaktywnie).
- **Sieć:** działa tylko gdy oba kompy są online w LAN 192.168.0.x. Po sleep trzeba obudzić cel.
- **Po restarcie celu:** sshd wystartuje sam (autostart ustawiony).

## Status
✅ Skonfigurowane i przetestowane — `ssh merli@192.168.0.97 whoami` zwraca poprawnie.
