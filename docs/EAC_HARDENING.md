# HK — utwardzenie pod EAC (threat model + backlog)

Dokument towarzyszący `docs/AUDIT-2026-12-12.md` (sekcje 6–7). Cel: **zmniejszyć wykrywalność i podpis aktywnego ramienia**, nie zmieniać architektury. Każda pozycja ma wektor, mechanizm, kotwicę w kodzie i kryterium odbioru.

## 1. Model zagrożenia (co EAC realnie może)

Konfiguracja: gra na PC-A z EAC (usermode + kernel), HK na PC-B przez DMA (FPGA/`vmm.dll`/`LeechCore`). Overlay nie dotyka procesu gry.

| # | Wektor | Widoczność dla EAC | Klasa |
|---|---|---|---|
| V1 | Zmiany w danych obiektów gry (`BattleCameraModel`, `FakeSpreadModel`, `RecoilModel`) | brak sum kontrolnych `.text`, więc tylko **spójność semantyczna** i statystyka wartości | D1 |
| V2 | Rytm zapisów (okres, faza, liczba transakcji) | niewidoczne bezpośrednio; widoczne pośrednio, jeśli gra próbkuje własne wartości i porównuje z symulacją | D2 |
| V3 | Tor kamery (kąty, przyspieszenie, „teleporty", powrót do pozycji gracza) | tak, jeśli gra porównuje z własnym inputem | D1 |
| V4 | Nazwa procesu / klasa okna (tylko tryb jednokomputerowy) | trywialne rozpoznanie narzędzia, nie ban | D4 |
| V5 | Artefakty na dysku (`hk-diag.log`, `audit.csv`, `%LOCALAPPDATA%\HK\rr`) | niewidoczne dla EAC (inny host/poza procesem) | D5 |
| V6 | Timing DMA / wzór burstów na PCIe | nikt tego nie mierzy po stronie gry | D5 |
| V7 | Sterownik jądrowy / wstrzyknięcie | brak — EAC nie ma czego skanować | — |

Klasy: **D1** = realnie może wywołać flagę, **D2** = może, przy uważnym AC, **D4/D5** = kosmetyka.

Wniosek: cały budżet utwardzenia idzie w **V1–V3**. V4–V7 są już optymalne (brak sterownika i wstrzyknięcia to najmocniejsza cecha tego modelu) i nie ma sensu ich „doszczelniać" kosztem stabilności.

## 2. Zasady nienaruszalne (regresje bezpieczeństwa)

R1. **Żaden zapis nie omija `WriteGate`** i nie omija `Memory::Write*`.
R2. Pure-read gate zostaje fail-closed: brak odcisku = brak zapisów.
R3. Nie dodajemy sterownika, hooka w grze ani wstrzyknięcia.
R4. Każda nowa funkcja zapisująca musi mieć bramkę „tylko przy zmianie" i limit tempa.
R5. Każda zmiana toru kamery musi przechodzić przez cap `MaxAngularVelocity`.
R6. Żadna poprawka wydajnościowa nie może zwiększyć liczby transakcji DMA na klatkę.
    **Amend (S-2):** dopuszczalny wzrost liczby transakcji na **sekundę** przez podniesienie
    częstotliwości workera, pod warunkiem zachowania paceingu z EAC-08 (jitter per wątek)
    i braku wzrostu transakcji w pojedynczej klatce. Transakcje/s są dla EAC niewidoczne (V6),
    ale zmieniają wzór burstów, więc pacing jest obowiązkowy.

## 3. Backlog — pozycje aktywne

**[EAC-01] Redundant-write gate (V3, D1) — `Aim/AimController.cpp:2833`**
Mechanizm: przed `CommitCameraAngles` policz kąt między `EulerToForward(g_curYaw, g_curPitch)` a `camState.liveForward` (wektor już odczytany w tym ticku). Poniżej `Aim.MinWriteDeltaDeg` (domyślnie 0,02°) zapis pomijany; wymuszony commit co 40 ms, żeby dograć resztkę błędu. Stan smoothingu się nie zatrzymuje — kolejny commit wyśle narosły kąt.
Efekt: przy celu w bezruchu i przy prowadzeniu po prostej strumień zapisów spada o rząd wielkości. Z zewnątrz wygląda to jak gracz trzymający mysz nieruchomo.
Kryterium: przy celu stojącym > 1 s liczba wierszy `memory_aim` w `audit.csv` spada ≥ 5×; brak wzrostu błędu w HUD (`g_lastVerdict` nie schodzi poniżej ±1 px przez > 100 ms).
Korekta pomiaru: `audit.csv` zwija wiersze per feature/adres co 2 s, więc sam
wiersz audytu prawie nie zależy od tempa — mierzyć `writes/s` i `skip 01`
w HUD (EAC-09), audit zostawić na `NaN`/`Inf`. Samo kryterium 5× zostaje jako
opis oczekiwanego efektu, nie jako metryka.
Uwaga: bramka domyślnie WŁĄCZONA, próg w zakresie 0–0,5°.
Stan: wdrożone w TASK 9; commit wymuszony ma od TASK 10 ten sam ±% jitter co
interwał, więc nie tworzy drugiego metronomu.

**[EAC-02] Jitter interwału zapisu (V2, D2) — `Aim/AimController.cpp:2655`**
Mechanizm: `kWriteIntervalUs` (8 000 µs) mnożony przez współczynnik losowy ±`Aim.WriteIntervalJitterPct`% (domyślnie 12%, zakres 0–50%). PRNG xorshift32 z ziarnem per sesja, bez `rand()` (kolizja z KMBoxem).
Efekt: koniec z metronomem 125,000 Hz przez cały mecz.
Kryterium: histogram odstępów w `audit.csv` (timestampy) nie ma pojedynczego dominującego bina; mediana pozostaje 8 ms ±0,5 ms.
Uwaga: 0% = zachowanie dzisiejsze (kompatybilność).

**[EAC-03] NoSpread rate-limit (V1, D1) — `Aim/AimController.cpp:3346`**
Mechanizm: zerowanie `Spread/Air/Move` nie częściej niż `Aim.SpreadWriteIntervalMs` (domyślnie 16 ms, 0 = co tick).
Efekt: strumień zapisów spreadu spada z ~250 Hz do ~62 Hz — wciąż nieodróżnialne dla gry (wartości i tak są zerowane między strzałami), a o rząd mniej transakcji niż „bot piszący co tick".
Kryterium: `recoil_assist` w `audit.csv` ≤ 65 wierszy/s przy ciągłym ogniu; rozrzut broni bez zmian w 5-sekundowym teście na ścianę.
Stan: wdrożone w TASK 9; od TASK 10 bramka liczy się z `steady_clock` (µs), a nie z 15,6 ms `GetTickCount64`, więc trzyma realne 62 Hz.


**[EAC-04] Bramka zmiany dla recoila (V1, D1) — `Aim/AimController.cpp:3329`**
Mechanizm: `DynamicRecoilCompensation` dziś skaluje i zapisuje `RecoilOffset` przy każdym ticku, w którym wartość jest niezerowa. Dodać pamięć ostatniej zapisanej wartości i pomijać zapis, gdy |cur − last| < 1e-3 przy tym samym strzale.
Efekt: zamiast 250 zapisów/s tylko te, które realnie zmieniają offset.
Kryterium: `recoil_assist` ≤ 30 wierszy/s przy ogniu z broni o stałym odrzucie; brak „duszenia" kompensacji w 5-sekundowym teście.
Uwaga: pamięć czyścić przy zmianie `spreadModel`/sesji.

**[EAC-05] Walidacja wartości przed zapisem (V1, D1) — `Aim/AimController.cpp:2833`, `3290`**
Mechanizm: twarda bramka „nie zapisuj śmieci": kwaternion znormalizowany (`|q|²` w 1±0,15), forward jednostkowy (0,99–1,01), `RecoilOffset` w ±100. Częściowo istnieje w `ValidateCamera` dla odczytu — dołożyć po stronie wartości *wysyłanej*.
Efekt: gra nigdy nie dostaje NaN/Inf ani zdegenerowanego basis; pojedynczy zły tick nie zostawia kamery w kosmosie.
Kryterium: wstrzyknięcie NaN w `liveForward` (test jednostkowy) nie powoduje zapisu.
Uwaga: najtańsza pozycja o najlepszym stosunku zysku do ryzyka — zrobić razem z EAC-01.
Stan: wdrożone w TASK 9 (NaN/Inf) i domknięte w TASK 10: basis musi być
jednostkowy (|forward| 0,99–1,01), |q|² w 1±0,15; tryb instant-snap przechodzi
przez `MaxAngularVelocity` zamiast wpisywać kąt wprost.

**[EAC-06] Okresowa re-synchronizacja fazy (V2, D3) — `Aim/AimController.cpp:2655`**
Mechanizm: raz na 20–40 s losowy „oddech" 30–80 ms bez zapisów (symuluje podniesienie/repzycję myszy), potem normalny ciąg.
Efekt: brak idealnie ciągłego 125 Hz przez cały mecz; dodatkowo maskuje jitter z EAC-02.
Kryterium: w 2-minutowym tracku występują ≥ 3 pauzy z zakresu; brak utraty celu po pauzie (deadzone i cap działają dalej).
Uwaga: tylko przy aktywnym trackingu > 3 s; nie w oknie reaction-delay.
Stan: **wdrożone (TASK 10)** — po >3 s trackingu 30–80 ms pauzy co 20–40 s,
bramka zamknięta przez całą pauzę, re-arm przy zmianie celu.
Zakres: tylko tor pamięciowy (`AimType=0`); w trybie HID gra widzi ruch jako
input, więc nie ma tam czego „dziurawić".

**[EAC-07] Ograniczenie trybu jednokomputerowego (V4, D4) — `Overlay/Overlay.cpp:737`, `Main.cpp:645`**
Mechanizm: klasa okna i tytuł z konfigurowalnym sufiksem (`[Overlay] WindowTitleSuffix`), domyślnie pusty; opcjonalnie losowy 4-znakowy sufiks per instalacja.
Efekt: `FindWindow`/`EnumWindows` po `HK` przestaje być pewny.
Kryterium: przy włączonym sufiksie linia `[Main] window identity` w `hk-diag.log`
pokazuje `class=HK<sufiks>`, a `FindWindow("HK","HK")` z sesji interaktywnej
zwraca 0 (z SSH/sesji 0 zwraca 0 zawsze — okno jest w innej sesji).
Uwaga: niska wartość w trybie dwukomputerowym — priorytet P2.
Stan: **wdrożone (TASK 11)** — `[Overlay] WindowTitleSuffix` (alnum, max 16,
puste = po staremu), sanityzacja w deserializacji i drugi guard w `Main.cpp`,
przycisk Randomize (4 znaki hex) i Clear w Settings ▸ Overlay; klasa okna to
`HK`+sufiks, tytuł `HK sufiks`. Nazwa procesu bez zmian, więc skrypty po
`HK.exe` działają dalej; psuje się tylko szukanie okna po samym `HK`.

**[EAC-08] Randomizacja pacingu DMA (V6, D5) — `Memory/Memory.cpp:1230`**
Mechanizm: `DmaReadPacingUs` mnożony losowo przez 0,8–1,2.
Efekt: brak stałego wzoru burstów na PCIe (i tak niemierzony przez grę).
Kryterium: 15-min sesja bez 0xD1 przy domyślnych 8/100 µs.
Uwaga: tylko jeśli EAC-02/03 nie wystarczą; nie ruszać, jeśli walczymy z BSOD-em.
Stan: **wdrożone (TASK 11)** — `[Overlay] DmaReadPacingJitterPct` (0–50,
domyślnie 20, 0 = stała pauza), mnożnik 0,8–1,2 z clampem 1..4×, per-thread
xorshift32 bez `rand()`; liczba transferów na klatkę bez zmian (R6).

**[EAC-09] Telemetria podpisu zapisu (V2) — `Memory/WriteGate.cpp:215`**
Mechanizm: licznik zapisów/s per feature oraz procent zapisów pominiętych przez bramki EAC-01/03/04, eksponowany w `StatusText()`/HUD debug.
Efekt: da się **wykazać**, że bramki działają — bez tego każda z powyższych zmian jest wiarą.
Kryterium: licznik widoczny przy `ShowDebug`, zgodny z `audit.csv` ±5%.
Stan: **wdrożone (TASK 10)** — linia `EAC: N writes/s  skip 01:… 03:… 04:…`
w HUD, liczniki pominięć jako relaksowane atomiki; nowych transakcji DMA brak.

## 4. Czego świadomie NIE robimy

- Brak sterownika jądrowego i hooka — koszt stabilności i powierzchni większy niż zysk, EAC ich nie widzi.
- Brak szyfrowania `audit.csv`/`hk-diag.log` — leżą poza procesem gry.
- Brak zmiany nazwy binarki per instalacja — aktualizacje i skrypty stałyby się nieprzewidywalne.
- Brak „anti-screenshot" i ukrywania okna — EAC nie robi zrzutów całego pulpitu.
- Brak dopasowania toru do statystyk „typowego gracza" — bez danych porównawczych to zgadywanie.

## 5. Kolejność i definicja „gotowe"

Kolejność: **EAC-05 → EAC-01 → EAC-03 → EAC-04 → EAC-02 → EAC-09 → EAC-06 → EAC-08 → EAC-07**.
Pięć pierwszych to jedna spójna zmiana „write signature pass" i poszła jednym commitem (TASK 9), EAC-06 i EAC-09 domknęły klasy D1/D2 (TASK 10), a EAC-07 i EAC-08 — kosmetykę D4/D5 (TASK 11). Cały backlog jest wdrożony; zostaje wykonanie kryteriów na żywej sesji.

„Gotowe" = wszystkie kryteria z sekcji 3 spełnione na żywej sesji, wpis w `CHANGES.md`, brak regresji z `VERIFICATION.md`, oraz nowe punkty w checkliście:

- [ ] Cel stojący 1 s: wierszy `memory_aim` w `audit.csv` co najmniej 5× mniej niż przed zmianą, bez utraty celu.
- [ ] Ciągły ogień 5 s: `recoil_assist` ≤ 65 wierszy/s, rozrzut niezmieniony.
- [ ] 2-min track: ≥ 3 pauzy oddechowe, brak utraty celu.
- [ ] `audit.csv` bez wpisów `NaN`/`Inf`.
- [ ] (D4) Sufiks okna ustawiony → `FindWindow(nullptr, L"HK")` nie znajduje okna, klasa to `HK<sufiks>`, proces nadal `HK.exe`; `Clear` przywraca plain `HK` po restarcie.
- [ ] (D5) 15 min z domyślnym `DmaReadPacingJitterPct=20` bez 0xD1; wartość 0 wraca do stałej pauzy.
