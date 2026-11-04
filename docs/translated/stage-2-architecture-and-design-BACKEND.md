# Dokument Etap 2: Architektura systemu i projekt techniczny (Architecture & Technical Design)

---

## 1. Architektura i projekt systemu

### 1.1 Backend: moduły i ich zadania

Backend kompilatora dostaje od frontendu handoff IR (HIR) i na jego podstawie tworzy natywny plik wykonywalny dla wybranej platformy (CPU albo GPU NVIDIA). Backend działa *bez szerszego kontekstu*: wszystko, co wymaga wiedzy o całym programie (typy, czystość funkcji, rekurencja, sposób użycia wartości), liczy frontend i zapisuje w HIR. Backend nie interpretuje programu. Cały kod, łącznie z przepływem sterowania i kodem hosta, jest kompilowany do LLVM IR. Ręcznie pisany kod to tylko mała biblioteka runtime, którą wywołuje wygenerowany kod.

HIR to mały, leniwy (lazy), wyższego rzędu (higher-order) język rdzeniowy po lambda lifting (podobny do STG z GHC). Zawiera:
- globalne funkcje o znanej liczbie argumentów (known arity) i bez zmiennych wolnych,
- CAF-y (leniwe stałe globalne),
- `let`, `if`, `match`,
- konstruktory (`pack`),
- wywołania funkcji i funkcji wbudowanych (built-ins),
- jawny world token, który ustala kolejność efektów IO.

Backend składa się z następujących etapów:

```mermaid
flowchart TD
    JSON["HIR (JSON)"] --> PARSE["Parsowanie HIR + weryfikacja"]
    PARSE --> IMPORT["Import: AST HIR do funcy + arith + scf + func"]
    IMPORT --> FOPT["Optymalizacje funkcyjne (passy MLIR)"]
    FOPT --> REG["Region formation: CFG z czystych kerneli DAG"]
    REG --> STD["funcy do std (func/arith/scf + tensor/linalg)"]
    STD --> TOPT["Optymalizacje tensorów: fusion, tiling, bufferization"]
    TOPT --> CPU["Ścieżka CPU: vector do LLVM (AVX-512)"]
    TOPT --> GPU["Ścieżka GPU: gpu do NVVM do cubin"]
    STD --> RT["funcy do runtime: thunki, domknięcia, ADT do llvm + wywołania libfuncyrt"]
    CPU --> LINK["LLVM IR do pliku obiektowego, linkowanie z libfuncyrt (+ CUDA runtime)"]
    GPU --> LINK
    RT --> LINK
    LINK --> BIN["Natywny plik wykonywalny"]
```

#### Parsowanie i weryfikacja HIR

Dokument JSON jest parsowany do drzewa AST w pamięci (`funcy::hir::Program`). Następnie weryfikator sprawdza, czy struktura programu jest poprawna:
- lokalne identyfikatory są unikalne i związane,
- nazwy funkcji, CAF-ów i funkcji wbudowanych są znane,
- liczba argumentów funkcji wbudowanych i konstruktorów się zgadza,
- (gdy frontend zacznie je wysyłać) typy i kształty (shapes) w każdym wywołaniu funkcji wbudowanej są spójne.

Niepoprawne wejście jest odrzucane, zanim powstanie jakikolwiek kod MLIR. Komunikat błędu wskazuje miejsce w JSON-ie (np. `funcs[3].body.args[1]`).

#### Import (HIR do MLIR)

Prosta, jednoprzebiegowa translacja AST do MLIR, węzeł po węźle. Importer nie podejmuje żadnych decyzji optymalizacyjnych. Jego zadanie to wiernie zapisać znaczenie programu w dialekcie `funcy` oraz w standardowych dialektach MLIR (`arith` dla funkcji wbudowanych i literałów, `scf` dla `if`, `func` dla funkcji). Leniwość, częściowa aplikacja (partial application), ADT i world token zostają zachowane w IR (w typach, traitach operacji i atrybutach). Dzięki temu późniejsze passy nie muszą ich odkrywać na nowo.

Na start (kamień milowy B1) ten sam importer może działać w trybie *strict-subset*. W tym trybie generuje od razu zwykłe `func`/`arith`/`scf` dla programów, które używają tylko pełnych (saturated) wywołań i funkcji wbudowanych.

#### Optymalizacje funkcyjne

Całe rozumowanie „funkcyjne" jest zaimplementowane jako passy MLIR na dialekcie `funcy`. Passy są uruchamiane w pętli (simplifier loop):

- **Arity resolution:** zamiana `apply(pap f a, b)` na znane, pełne wywołanie; rozbijanie wywołań z nadmiarem argumentów (over-saturated).
- **Strictification i worker/wrapper:** na podstawie adnotacji użycia od frontendu (`0 ? 1 S L`) albo własnej analizy demand w backendzie wartości są liczone od razu (eagerly), usuwane są pary `thunk`/`force`, a typ `lazy<T>` jest zamieniany na `T`.
- **Inlining i canonicalisation:** standardowy inliner MLIR, CSE (common sub-expression elimination), DCE (dead code elimination) i canonicalisation. Działają one dzięki poprawnym traitom czystości i spekulacji na operacjach `funcy`. Do tego case-of-known-constructor folding.
- **Specjalizacja funkcji wyższego rzędu (podejście jak w szablonach):** kopiowanie funkcji takich jak `map f` dla każdego konkretnego `f` i ich inlining. Potem sprawdzenie rekurencji (silnie spójne składowe grafu wywołań, SCC) dla funkcji używanych wewnątrz map na tensorach.
- **Let-floating i rekurencja ogonowa:** przenoszenie leniwych wiązań do tych gałęzi, które ich potrzebują; zamiana wywołań ogonowych funkcji samej siebie na pętle (`scf.while`).

#### Region formation

Program jest zamieniany na graf przepływu sterowania (CFG) na poziomie hosta. Węzły tego grafu to **DAG-i czystych, ścisłych (strict) i nierekurencyjnych obliczeń**. Każdy DAG jest wydzielany do osobnej funkcji-kernela.

Nie zawsze jest to konieczne: dla dużych DAG-ów możemy szukać heurystyk, które je podzielą. Główny problem polega na tym, że alokacja pamięci musi się synchronizować pomiędzy kolejnymi wywołaniami kerneli DAG — nawet jeśli używamy alokatora w runtime, który bierze pamięć z wcześniej zaalokowanej puli sterownika CUDA.

Granice regionów stawiamy przy:
- `if`-ach z warunkiem znanym dopiero w czasie działania programu,
- wywołaniach funkcji rekurencyjnych,
- operacjach IO (łańcuch world tokenów).

Ten pass działa późno, po specjalizacji i inliningu, żeby DAG-i były jak największe.

*Uwaga (poza MVP)* — w tym miejscu możemy dodawać adnotacje (zapisywane później w ABI `funcy::tensor<>`), używane do wykonania spekulatywnego. Można to zrobić za pomocą osobnego wątku zarządzanego przez runtime. Taki wątek obserwuje główny potok wykonania i próbuje przewidzieć, które tensory mogą być potrzebne w przyszłości. Jeśli coś wykryje, sprawdza obciążenie sprzętu i uruchamia obliczenie. Wtedy kernel DAG, który zależy od tego tensora, może przy uruchomieniu zauważyć, że tensor jest już w trakcie liczenia, i po prostu na niego poczekać. To prowadzi do mocno asynchronicznego potoku, co może być naturalnym kierunkiem rozwoju backendu.

#### Lowering i generowanie kodu

- **funcy do std:** ścisły, otypowany kod jest zamieniany na `func`/`arith`/`scf`. Tensorowe funkcje wbudowane są zamieniane na nazwane operacje `linalg` albo `linalg.generic` na wartościach `tensor` (semantyka wartości).
- **Optymalizacje tensorów:** element-wise fusion producentów i konsumentów `linalg`, tiling oraz One-Shot Bufferization (z użyciem informacji o liniowości z adnotacji użycia `1`, żeby robić aktualizacje w miejscu — in-place).
- **Ścieżka CPU:** `linalg` do `vector` do `scf`/`cf` do dialektu LLVM do LLVM IR. Szerokość wektora jest brana z docelowego CPU (AVX-512). Do porównań trzymamy też wersję skalarną (bez wektoryzacji).
- **Ścieżka GPU:** `linalg` do pętli równoległych do dialektu `gpu` (kernel outlining) do NVVM do cubin/PTX, który jest osadzany w pliku wykonywalnym hosta. Do tego uruchamianie kerneli po stronie hosta i transfery host–urządzenie.
- **funcy do runtime:** pozostałe leniwe i wyższego rzędu konstrukcje (thunki, częściowe aplikacje, konstruktory, CAF-y, nieznane wywołania) są zamieniane na dialekt LLVM i wywołania `libfuncyrt`.
- **Emisja:** LLVM IR jest tłumaczony do pliku obiektowego i linkowany z `libfuncyrt` (oraz z CUDA runtime dla celu GPU).

#### Biblioteka runtime (`libfuncyrt`)

Mała biblioteka w C/C++ z interfejsem C ABI, wywoływana przez wygenerowany kod. Zapewnia:
- start programu i zarządzanie jego cyklem życia,
- obiekty na stercie (thunki, domknięcia, wartości ADT),
- alokację buforów tensorów i zliczanie referencji,
- transfery host–urządzenie i uruchamianie kerneli (z użyciem gotowych wrapperów CUDA runtime z MLIR),
- IO (wypisywanie wartości prostych, napisów i tensorów),
- zgłaszanie błędów w czasie działania.

### 1.2 Projekt modułów: interfejsy, zależności, warstwy

Backend jest napisany w C++ na bazie MLIR/LLVM i ma układ typowy dla projektów MLIR spoza głównego drzewa (out-of-tree):

| Moduł           | Lokalizacja                      | Zadanie                                                                   |
| :-------------- | :------------------------------- | :------------------------------------------------------------------------ |
| `hir`           | `include/funcy/hir`, `lib/hir`   | AST HIR, parser JSON, weryfikator, printer, tabela funkcji wbudowanych    |
| `dialects`      | `dialects/funcy`                 | dialekt `funcy`: typy i operacje (ODS / TableGen)                         |
| `conversions`   | `conversions/`                   | importer `hirToFuncy`, konwersje `FuncyToStd`, `FuncyToRuntime`           |
| `transforms`    | `transforms/`                    | passy optymalizacyjne na `funcy` i `linalg`                               |
| `pipelines`     | `pipelines/`                     | nazwane potoki passów (`cpu`, `gpu`, `debug`)                             |
| `targets`       | `targets/`                       | opcje platformy docelowej, emisja LLVM IR, pliki obiektowe                |
| `runtime`       | `runtime/`                       | `libfuncyrt`, niezależny od MLIR/LLVM                                     |
| `tools`         | `tools/`                         | `funcy-compile` (driver), `funcy-opt` (narzędzie do testowania passów)    |

Zależności idą tylko w dół. Każdy katalog to osobna biblioteka CMake, co wymusza ten podział na warstwy (repozytorium już ma taką strukturę).

Zasady projektowe:
1. **Każdy lowering to pass MLIR** zadeklarowany w `Passes.td`, który da się przetestować osobno w `funcy-opt`. Jedynym wyjątkiem jest importer — to zwykła funkcja (`importProgram(const hir::Program &, MLIRContext &)`), bo jego wejściem nie jest MLIR (wzorzec z przykładu toy w MLIR).
2. **Konwersje używają infrastruktury wzorców MLIR** (`RewritePatternSet` + `ConversionTarget` + `TypeConverter`) i udostępniają funkcje `populateXxxPatterns(...)`. Dzięki temu potoki CPU i GPU korzystają z tych samych wzorców.
3. **Tylko w pipelines ustala się kolejność passów.** Driver `funcy-opt` i testy uruchamiają te same zarejestrowane potoki.
4. **Jedna tabela funkcji wbudowanych** (`hir/Builtins.def`: nazwa, liczba argumentów, sygnatura, rodzaj loweringu), wspólna dla weryfikatora, inferencji typów i loweringów.
5. **Jeden nagłówek ABI runtime** (`runtime/funcy_rt.h`), któremu po stronie kompilatora odpowiada tabela deklaracji funkcji runtime.

### 1.3 Opis głównych komponentów

#### Dialekt `funcy`

Dialekt zawiera tylko to, czego nie da się wyrazić standardowymi dialektami:

| Typ                    | Znaczenie                                         | Zamieniany na                         |
| :--------------------- | :------------------------------------------------ | :------------------------------------ |
| `!funcy.lazy<T>`       | `T`, które może być jeszcze nieobliczone (thunk)  | `!llvm.ptr` do obiektu na stercie     |
| `!funcy.data<"Name">`  | obliczona wartość ADT (tag + pola)                | `!llvm.ptr`, albo `i32` dla enumów    |
| `!funcy.fn`            | wartość funkcyjna (funkcja globalna albo PAP)     | `!llvm.ptr` do obiektu domknięcia     |
| `!funcy.world`         | token stanu IO                                    | nic (usuwany)                         |

Główne operacje:
- `funcy.func`,
- `funcy.caf` / `funcy.caf_ref`,
- `funcy.thunk` / `funcy.force` / `funcy.ready`,
- `funcy.call` (pełne wywołanie znanej funkcji),
- `funcy.pap` (częściowa aplikacja),
- `funcy.apply` (wywołanie nieznanej funkcji),
- `funcy.pack` / `funcy.match` (konstruktory i dopasowanie wzorców),
- `funcy.error`.

Czystość jest opisana traitami MLIR: `Pure` dla operacji, które tworzą wartości, oraz `NoMemoryEffect` + `NotSpeculatable` dla operacji, które mogą się nie zakończyć. Adnotacje użycia są trzymane jako atrybuty na wiązaniach (binders).

### 1.5 Wizja interfejsu użytkownika

Backend ma tylko interfejs wiersza poleceń. Zwykle uruchamia się go przez driver `funcyc`, który odpala frontend i backend:

```
funcyc program.fl [--target=cpu|gpu] [-O0..3] [--emit=ir|mlir|llvm] -o program
```

Narzędzi backendu można też używać bezpośrednio:

```
funcy-compile program.ir.json [--target=cpu|gpu] [-O0..3] [--emit=hir|mlir|llvm|obj|exe]
              [--print-ir-after-all] -o program
funcy-opt input.mlir --<pass-name> ...        # uruchamianie pojedynczych passów (rozwój / testy)
```

Błędy są zgłaszane jako diagnostyki MLIR w formacie `<location>: error: <message>`. Lokalizacja to ścieżka w JSON-ie do błędnego węzła HIR (a gdy frontend zacznie ją podawać — także pozycja w kodzie źródłowym).

### 1.6 Interfejsy zewnętrzne

| Interfejs            | Standard / format                                                       |
| :------------------- | :---------------------------------------------------------------------- |
| Wejście              | HIR jako JSON, opisany w `ir-design.md`                                 |
| Format pośredni      | MLIR w formie tekstowej / bytecode, LLVM IR                             |
| Wyjście              | pliki obiektowe ELF i pliki wykonywalne (Linux x86-64)                  |
| Kod GPU              | NVIDIA PTX / cubin przez NVVM, cel wybierany wersją SM                  |
| ABI runtime          | C ABI (`extern "C"`, typy o stałej szerokości)                          |
| Układ tensorów       | układ deskryptora memref z MLIR, wspólny dla kerneli i runtime          |
| Testy                | LLVM `lit` + `FileCheck`, GoogleTest dla testów jednostkowych           |

---

## 2. Uzasadnienie wyboru technologii

| Moduł / komponent             | Wybrana technologia                         | Rozważane alternatywy                          | Uzasadnienie i kompromisy                                                                                                                                                                                       |
| :---------------------------- | :------------------------------------------ | :--------------------------------------------- | :-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **IR / infrastruktura kompilatora** | **MLIR (przypięta wersja LLVM)**      | Bezpośrednie generowanie LLVM IR, TVM, XLA/StableHLO | IR wielopoziomowe: jedna infrastruktura do optymalizacji funkcyjnych, fuzji tensorów (`linalg`), bufferization i generowania kodu na CPU i GPU. Koszt: trudna nauka, niestabilne API C++ (dlatego wersja jest przypięta). |
| **Język implementacji**       | **C++17/20**                                | Rust (z bindingami do C API MLIR)              | Tylko API C++ w MLIR jest kompletne (ODS/TableGen, przepisywanie wzorców, infrastruktura passów). Frontend zostaje w Ruście; granica w postaci JSON-a rozdziela obie części.                                    |
| **Własny dialekt**            | **dialekt `funcy` (ODS / TableGen)**        | Bezpośredni import do `func`/`arith`           | Leniwość, częściowa aplikacja, ADT i efekty są zapisane jawnie, więc optymalizacje działają na IR zamiast odkrywać te własności na nowo. Koszt: własne operacje, weryfikatory i konwersje do utrzymania.          |
| **Operacje na tensorach**     | **`linalg` + `tensor`**                     | Ręcznie pisane kernele, wywołania BLAS         | Gotowe w MLIR element-wise fusion, tiling i wektoryzacja; zfuzjowane DAG-i to główne spodziewane przyspieszenie.                                                                                                |
| **Generowanie kodu CPU**      | **`vector` z MLIR do LLVM (AVX-512)**       | Tylko automatyczna wektoryzacja LLVM           | Jawna wektoryzacja dopasowana do kształtów; wersja skalarna zostaje do porównań.                                                                                                                                |
| **Generowanie kodu GPU**      | **`gpu` z MLIR + NVVM (CUDA)**              | Triton, ręcznie pisana CUDA, ROCm              | Ten sam potok co dla CPU aż do `linalg`; dostępny sprzęt to NVIDIA (RTX 4050). Innych producentów można dodać jako osobne ścieżki loweringu.                                                                     |
| **Format przekazania (handoff)** | **JSON**                                 | Protocol Buffers, bytecode MLIR, FlatBuffers   | Czytelny dla człowieka, łatwy do wygenerowania w Ruście (`serde`) i do debugowania. Koszt: wolniejsze parsowanie, bez znaczenia przy spodziewanych rozmiarach programów.                                        |
| **Biblioteka runtime**        | **C/C++ z C ABI, bez zależności od MLIR**   | Interpreter, zarządzany runtime                | Mała i przenośna; wywoływana bezpośrednio z wygenerowanego kodu; korzysta z wrapperów CUDA runtime z MLIR.                                                                                                      |
| **Budowanie i testy**         | **CMake + lit/FileCheck + GoogleTest**      | Bazel, własne skrypty testowe                  | Standard w projektach MLIR spoza głównego drzewa; każdy pass jest testowany osobno na plikach `.mlir`.                                                                                                          |

---

## 3. Kontrakt IR

Kontrakt wejściowy (handoff IR) jest opisany w `ir-design.md`. ABI runtime zostanie zdefiniowane w jednym nagłówku C, `funcy_rt.h` (planowany, jeszcze go nie ma w repozytorium).

---

**Podpis opiekuna (akceptacja architektury):** ............................................ **Data:** 05.11.2026
