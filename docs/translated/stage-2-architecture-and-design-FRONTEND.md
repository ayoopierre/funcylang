# Dokument Etap 2: Architektura systemu i projekt techniczny (Architecture & Technical Design)

---

## 1. Architektura i projekt systemu

### 1.1 Frontend

Frontend kompilatora przetwarza program źródłowy i przygotowuje go do dalszej pracy w backendzie. Jego główne zadania to:
- parsowanie kodu źródłowego,
- sprawdzanie typów (w tym sprawdzanie kształtów tensorów — tensor shapes),
- optymalizacje i przekształcenia typowe dla języków funkcyjnych,
- wygenerowanie reprezentacji pośredniej (IR), którą dostanie backend.

Frontend składa się z trzech głównych etapów: parsowania, sprawdzania typów i optymalizacji.

#### Parsowanie

Parser zamienia kod źródłowy na abstrakcyjne drzewo składni (AST), które opisuje strukturę programu.

Na tym etapie wykrywane są błędy składni i zgłaszane użytkownikowi. Gotowe AST trafia do etapu sprawdzania typów.

#### Sprawdzanie typów (type checking)

Ten etap sprawdza, czy program jest poprawny znaczeniowo (semantycznie), i zamienia AST na reprezentację pośrednią, wygodną do dalszego przetwarzania.

Składa się z kilku kroków:

1. **AST do Typed Intermediate Representation (TIR):** zamiana AST na TIR. Przy okazji sprawdzamy, czy użyte identyfikatory istnieją, i nadajemy im unikalne wewnętrzne ID. Dzięki temu kolejne etapy odróżniają różne deklaracje, nawet jeśli mają tę samą nazwę.

2. **Kind checking:** sprawdzanie poprawności wyrażeń typowych oraz deklaracji klas typów (type classes), deklaracji typów i definicji typów danych (datatypes).

3. **Type checking:** sprawdzanie ciał funkcji, wyznaczanie typów tam, gdzie trzeba (inferencja), i weryfikacja typów podanych jawnie. Tu też sprawdzamy kształty tensorów, żeby operacje na tensorach działały na zgodnych wymiarach.

4. **Dictionary passing transformation:** wywołania funkcji z klas typów są zamieniane na zwykłe wywołania funkcji metodą przekazywania słowników (dictionary passing). Ograniczenia klas typów są zapisane jawnie jako słowniki z implementacjami metod danej klasy.

5. **Type erasure:** zamiana TIR na IR bez typów (type-stripped IR). Usuwamy informacje o typach, których kolejne etapy już nie potrzebują. Wynikiem jest prostsza reprezentacja do optymalizacji.

Zarówno kind checking, jak i type checking używają algorytmów opartych na systemie typów Hindleya–Milnera, rozszerzonym o obsługę typów tensorowych.

#### Optymalizacje

Etap optymalizacji działa na IR bez typów. Wykonuje przekształcenia, które poprawiają wynikowy program i przygotowują go dla backendu.

Zaimplementowane optymalizacje i przekształcenia:

- **Lambda lifting:** zamiana zagnieżdżonych funkcji i lambd na funkcje najwyższego poziomu (top-level). Zmienne przechwycone z otaczającego zakresu są przekazywane jawnie jako dodatkowe argumenty funkcji.

- **Usage and strictness analysis:** analiza tego, jak używane są wyrażenia i argumenty funkcji, w tym czy na pewno trzeba je obliczyć. Wyniki pomagają kolejnym przekształceniom podejmować lepsze decyzje optymalizacyjne.

- **Function inlining:** zastępowanie wywołań funkcji ich ciałami. Może to usunąć koszt wywołania i otworzyć drogę do kolejnych optymalizacji.

- **Dead code elimination:** usuwanie wyrażeń i definicji, które nie wpływają na widoczne zachowanie programu.

Po wykonaniu wszystkich przekształceń IR jest zapisywane (serializowane) do formatu JSON i przekazywane do backendu.


---

## 2. Uzasadnienie wyboru technologii

| Moduł / komponent | Wybrana technologia | Rozważane alternatywy                          | Uzasadnienie i kompromisy                                                  |
| ----------------- | ------------------- | ---------------------------------------------- | -------------------------------------------------------------------------- |
| **Parser**        | **lalrpop**         | Ręczna implementacja (recursive descent)       | Łatwiejsza implementacja i utrzymanie, możliwie lepsza wydajność           |

---

## 3. Kontrakt IR

opisany w `ir-design.md`

---

**Podpis opiekuna (akceptacja architektury):** ............................................ **Data:** 05.11.2026
