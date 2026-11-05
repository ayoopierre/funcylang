# Dokument Etap 2: Architektura systemu i projekt techniczny (Architecture & Technical Design)

---

## 1. Architektura i projekt systemu

### 1.1 Frontend

Frontend kompilatora odpowiada za przetworzenie programu źródłowego i przygotowanie go do dalszej kompilacji przez backend. Do jego głównych zadań należą:
- parsowanie kodu źródłowego,
- sprawdzanie typów (w tym weryfikacja kształtów tensorów — tensor shapes),
- stosowanie optymalizacji i przekształceń charakterystycznych dla języków funkcyjnych,
- generowanie reprezentacji pośredniej (IR) przekazywanej do backendu.

Frontend składa się z trzech głównych etapów: parsowania, sprawdzania typów oraz optymalizacji.

#### Parsowanie

Parser przekształca kod źródłowy w abstrakcyjne drzewo składni (AST), które odzwierciedla strukturę składniową programu.

Na tym etapie wykrywane są błędy składniowe, które następnie zgłaszane są użytkownikowi. Otrzymane drzewo AST stanowi wejście etapu sprawdzania typów.

#### Sprawdzanie typów (type checking)

Etap sprawdzania typów odpowiada za weryfikację poprawności semantycznej programu oraz przekształcenie drzewa AST w reprezentację pośrednią odpowiednią do dalszego przetwarzania.

Etap ten obejmuje następujące kroki:

1. **AST do Typed Intermediate Representation (TIR):** przekształcenie drzewa AST w reprezentację TIR, połączone ze sprawdzeniem istnienia przywoływanych identyfikatorów i nadaniem im unikalnych identyfikatorów wewnętrznych. Pozwala to kolejnym etapom rozróżniać deklaracje, nawet jeśli mają one tę samą nazwę.

2. **Kind checking:** weryfikacja poprawności wyrażeń typowych oraz deklaracji klas typów (type classes), deklaracji typów i definicji typów danych.

3. **Type checking:** sprawdzanie ciał funkcji, inferencja typów tam, gdzie jest to konieczne, oraz weryfikacja typów zadeklarowanych jawnie. Krok ten obejmuje również sprawdzanie kształtów tensorów, co gwarantuje, że operacje tensorowe są wykonywane na zgodnych wymiarach.

4. **Dictionary passing transformation:** przekształcenie wywołań funkcji należących do klas typów w zwykłe wywołania funkcji z wykorzystaniem techniki przekazywania słowników (dictionary passing). Ograniczenia klas typów są reprezentowane jawnie za pomocą słowników zawierających odpowiednie implementacje metod danej klasy.

5. **Type erasure:** przekształcenie reprezentacji TIR w reprezentację pośrednią pozbawioną typów (type-stripped IR). Usuwane są informacje o typach, które nie są już potrzebne na dalszych etapach kompilacji, co daje prostszą reprezentację na potrzeby optymalizacji.

Zarówno kind checking, jak i type checking wykorzystują algorytmy oparte na systemie typów Hindleya–Milnera, rozszerzonym o obsługę typów tensorowych.

#### Optymalizacje

Etap optymalizacji operuje na reprezentacji pośredniej pozbawionej typów i stosuje przekształcenia, których celem jest ulepszenie wynikowego programu oraz przygotowanie go dla backendu.

Zaimplementowane optymalizacje i przekształcenia programu obejmują:

- **Lambda lifting:** przekształcenie zagnieżdżonych definicji funkcji i lambd w funkcje najwyższego poziomu (top-level). Zmienne przechwycone z otaczającego zakresu są przekazywane jawnie jako dodatkowe argumenty funkcji.

- **Usage and strictness analysis:** analiza sposobu użycia wyrażeń i argumentów funkcji, w tym ustalenie, czy ich obliczenie jest wymagane. Wyniki analizy mogą być wykorzystywane przez kolejne przekształcenia do podejmowania trafniejszych decyzji optymalizacyjnych.

- **Function inlining:** zastępowanie wywołań funkcji ich ciałami, co może wyeliminować narzut związany z wywołaniem i umożliwić zastosowanie dalszych optymalizacji.

- **Dead code elimination:** usuwanie wyrażeń i definicji, które nie mają wpływu na obserwowalne zachowanie programu.

Po zastosowaniu wszystkich przekształceń wynikowa reprezentacja pośrednia jest serializowana do formatu JSON i przekazywana do backendu.


---

## 2. Uzasadnienie wyboru technologii

| Moduł / komponent | Wybrana technologia | Rozważane alternatywy                          | Uzasadnienie i kompromisy                                                              |
| ----------------- | ------------------- | ---------------------------------------------- | -------------------------------------------------------------------------------------- |
| **Parser**        | **lalrpop**         | Implementacja ręczna (recursive descent)       | Łatwość implementacji i utrzymania; implementacja ręczna mogłaby zapewnić wyższą wydajność |

---

## 3. Kontrakt IR

Opisany w `ir-design.md`.

---

**Podpis opiekuna (akceptacja architektury):** ............................................ **Data:** 05.11.2026
