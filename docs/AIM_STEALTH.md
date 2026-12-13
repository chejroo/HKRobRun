# HK — stealth-first reguły aimu (S-0)

Dokument nadrzędny wobec `AIM.md`: **celem jest niewykrywalność, skuteczność jest podporządkowana.**
Uzupełnia `EAC_HARDENING.md` (wektory V1–V7, zasady R1–R6) o stronę zachowania wejścia.

## 1. Kanał detekcji

Konfiguracja: gra z EAC na PC-A, HK na PC-B, odczyt przez DMA, ruch przez Makcu.

| Kanał | Widoczność dla EAC | Klasa |
|---|---|---|
| Odczyty DMA (pozycje, kości, BVH) | brak — EAC nie ma wglądu w PCIe | V6/V7 |
| Zapisy do pamięci (`BattleCameraModel`, `RecoilModel`, `FakeSpreadModel`) | spójność semantyczna i statystyka wartości | V1 |
| Rytm zapisów | pośrednio | V2 |
| **Kinematyka wejścia HID (kąty, prędkości, przerwy, kadencja)** | **tak — to jedyny realny kanał** | **V3 / D1** |
| Nazwa procesu, klasa okna, pliki na dysku gry | trywialne, bez bana | V4/V5 |

Wniosek: każda decyzja aimu jest decyzją o sygnaturze wejścia. Odczyty są darmowe, zapisy nie.

## 2. Reguły S1–S14 (nienaruszalne)

S1. Funkcja wchodzi tylko wtedy, gdy da się ją wyrazić jako ruch ręki; inaczej zostaje za flagą, domyślnie OFF.
S2. Reakcja z rozkładu, nigdy stała; szerokość rozkładu losowana per starcie.
S3. Prędkość: podtrzymanie ~250–350°/s, sufit flicków ~600°/s; nigdy snap.
S4. Szum zawsze, także na stojącym celu; **w countach, minimum 1 count** (piksele giną w kwantyzacji).
S5. Nigdy idealne zatrzymanie: martwa strefa oscyluje, 0,5–1,5 px przestrzelenia na 30–40% dojazdów.
S6. Zmiana kości z dwell ≥ 150 ms; brak flip-flopa per klatka.
S7. Głowa nie zawsze: mieszanka z eskalacji, dystansu, spreadu i pancerza; udział głowy w ludzkim paśmie.
S8. Lead z szumem ±10–15%, okazjonalny niedolot, zależny od pingu.
S9. Odrzut kompensowany częściowo (70–85%), nigdy w 100%.
S10. Zero zapisów do pamięci, dopóki funkcja działa bez nich.
S11. Kadencja raportów HID z jitterem; iniekcja wg kadencji urządzenia, nie workera.
S12. Degradacja bezpieczna: brak offsetu = zachowanie wolniejsze i prostsze, nie „idealne na półdanych”.
S13. Zmiana kości i celu: dwell + losowe opóźnienie, żadnych okrągłych stałych.
S14. Okazjonalne celowe pudło przy pierwszym kontakcie i na długim dystansie.

## 3. Bramka odbioru

Każda partia zmian ma wypełnioną tabelę: funkcja → klasa wektora → oczekiwany wpływ →
mitygacja → kryterium. Brak tabeli = brak merge'a. Regresja sygnatury kosztem skuteczności
jest domyślnie akceptowana, odwrotna wymaga uzasadnienia.

## 4. Dług stealth (stan przed S-0b)

1. `HandJitter=false` → idealna linia.
2. `MaxAngularVelocity=700` → za szybko na podtrzymanie, brak profilu prędkości (efekt „szyny”).
3. `TargetSwitchDelay=80` → szybko i zawsze tyle samo.
4. `HardLock=true` → cel nieodpuszczany.
5. Band reakcji o stałym kształcie.
6. Eskalacja po dokładnie 2 trafieniach, okrągłe progi.
7. Fallback „odsłonięta część” bez dwell → skakanie po kościach.
8. `Prediction` bez szumu → idealny lead.
