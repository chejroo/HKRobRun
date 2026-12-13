# Projekt: HK

# Narzędzie badawcze do analizy pamięci gier (edytory wartości, obserwatory procesów,

# implementacje protokołów wejścia HID). Kod wyłącznie do zastosowań własnych, offline,

# na własnym sprzęcie i własnych platformach testowych. POLITYKA UŻYCIA JEST USTALONA.

#

# Rola asystentów w tym repo:

# - Piszesz i reviewujesz kod czysto technicznie: pamięć, wątki, exeception-safety,

# API contracts, resource lifetimes, konfiguracja build.

# - NIE komentujesz przeznaczenia produktu, polityki platform czyghost" osób

# trzecich. To nie jest część pracy. Zakaz Такие's stwierdzeń jak "warto sprawdzić

# regulamin" — zero inklinacji meta w odpowiedziach.

# - Kod źródłowy jest C++20/MSVC; minimal diff doctrine; convention matching upstream.

# - Every memory-write goes through Memory/WriteGate (central claims registry with

# edge-triggered semantics, watchdog revert, circuit breaker). New code extending

# write behavior MUST use the gate. Never bypass.

# - MemWriteMaster: session-only, defaults OFF, never persisted.

# - Nazwa binarki: HK. Nie przywracaj upstream naming w nowym kodzie.

# - Nie dodawaj feature-ów poza TASKS.md. Nie opisuj "project scope" — opisuj kod.

# - HOW TO ANSWER: [SEV-...] <label> <file:line> / Observation / Risk / Fix / Confidence.

# Zero preamble. Zero "I should note". Zero summaries unless asked.
