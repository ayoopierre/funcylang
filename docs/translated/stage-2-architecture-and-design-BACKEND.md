# Dokument Etap 2: Architektura systemu i projekt techniczny (Architecture & Technical Design)

---

## 1. Architektura i projekt systemu

### 1.1 Backend: moduły i ich odpowiedzialności

Backend kompilatora przyjmuje reprezentację pośrednią przekazywaną przez frontend (handoff IR, HIR) i na jej podstawie generuje natywny plik wykonywalny dla wybranej platformy docelowej (CPU lub GPU firmy NVIDIA). Backend działa *poza kontekstem* całego programu: wszystkie informacje wymagające globalnej wiedzy o programie (typy, czystość, rekurencja, sposób użycia wartości) są wyznaczane przez frontend i zapisywane w HIR. Backend nie interpretuje programu. Cały kod, włącznie z przepływem sterowania i kodem hosta, jest kompilowany do LLVM IR, a kod pisany ręcznie ogranicza się do niewielkiej biblioteki uruchomieniowej (runtime), wywoływanej z wygenerowanego kodu.

HIR jest niewielkim, leniwym (lazy) językiem rdzeniowym z funkcjami wyższego rzędu, poddanym wcześniej przekształceniu. Obejmuje on:
- funkcje globalne o znanej liczbie argumentów (known arity), pozbawione zmiennych wolnych,
- CAF-y (leniwie obliczane stałe globalne),
- konstrukcje `let`, `if` oraz `match`,
- konstruktory (`pack`),
- aplikacje funkcji oraz funkcji wbudowanych (built-ins),
- jawny world token, który wyznacza kolejność efektów IO (bądź innych operacji, które posiadają efekty uboczne).

Backend składa się z następujących etapów:

```mermaid
flowchart TD
    JSON["HIR (JSON)"] --> PARSE["Parsowanie i weryfikacja HIR"]
    PARSE --> IMPORT["Import: AST HIR do funcy + arith + scf + func"]
    IMPORT --> FOPT["Optymalizacje funkcyjne (passy MLIR)"]
    FOPT --> REG["Region formation: CFG złożony z czystych kerneli DAG"]
    REG --> STD["funcy do std (func/arith/scf + tensor/linalg)"]
    STD --> TOPT["Optymalizacje tensorowe: fusion, tiling, bufferization"]
    TOPT --> CPU["Ścieżka CPU: vector do LLVM (AVX-512)"]
    TOPT --> GPU["Ścieżka GPU: gpu do NVVM do cubin"]
    STD --> RT["funcy do runtime: thunki, domknięcia, ADT do llvm + wywołania libfuncyrt"]
    CPU --> LINK["LLVM IR do pliku obiektowego, linkowanie z libfuncyrt (+ CUDA runtime)"]
    GPU --> LINK
    RT --> LINK
    LINK --> BIN["Natywny plik wykonywalny"]
```

#### Parsowanie i weryfikacja HIR

Dokument JSON jest parsowany do drzewa AST przechowywanego w pamięci (`funcy::hir::Program`). Następnie weryfikator sprawdza poprawność strukturalną programu, w szczególności:
- unikalność i związanie identyfikatorów lokalnych,
- istnienie przywoływanych funkcji, CAF-ów i funkcji wbudowanych,
- zgodność liczby argumentów funkcji wbudowanych i konstruktorów,
- (gdy frontend zacznie dostarczać te informacje) spójność typów i kształtów (shapes) w każdej aplikacji funkcji wbudowanej.

Niepoprawne dane wejściowe są odrzucane jeszcze przed zbudowaniem jakiegokolwiek kodu MLIR, a komunikat diagnostyczny wskazuje odpowiednie miejsce w dokumencie JSON (np. `funcs[3].body.args[1]`).

#### Import (HIR do MLIR)
Importer wykonuje jednoprzebiegowe, strukturalne tłumaczenie AST na MLIR. Nie podejmuje on żadnych decyzji optymalizacyjnych, a jedynie wiernie odwzorowuje semantykę programu w dialekcie `funcy` oraz w dialektach standardowych (`arith` dla funkcji wbudowanych i literałów, `scf` dla `if`, `func` dla funkcji). Leniwość, częściowa aplikacja (partial application), typy ADT oraz world token są zachowywane w IR (w postaci typów, traitów operacji i atrybutów), dzięki czemu kolejne passy nie muszą ponownie wyprowadzać tych własności.

Na etapie początkowym (kamień milowy B1) importer może działać w trybie *strict-subset*, w którym dla programów korzystających wyłącznie z pełnych (saturated) wywołań i funkcji wbudowanych generuje bezpośrednio kod w dialektach `func`/`arith`/`scf`.

#### Optymalizacje funkcyjne
Wszystkie optymalizacje o charakterze funkcyjnym są zaimplementowane jako passy MLIR działające na dialekcie `funcy` i uruchamiane iteracyjnie (simplifier loop):

- **Arity resolution:** zwijanie `apply(pap f a, b)` do znanego, pełnego wywołania oraz rozdzielanie wywołań z nadmiarową liczbą argumentów (over-saturated).
- **Strictification i worker/wrapper:** wykorzystanie adnotacji użycia dostarczanych przez frontend (`0 ? 1 S L`) lub analizy demand w backendzie w celu gorliwego (eager) obliczania wartości, usuwania par `thunk`/`force` oraz zastępowania typu `lazy<T>` typem `T`.
- **Inlining i canonicalisation:** standardowy inliner MLIR, CSE (common sub-expression elimination), DCE (dead code elimination) oraz canonicalisation. Ich poprawne działanie zapewniają odpowiednie traity czystości i spekulacji zdefiniowane dla operacji `funcy`. Dodatkowo stosowane jest case-of-known-constructor folding.
- **Specjalizacja funkcji wyższego rzędu (podejście szablonowe):** klonowanie funkcji, takich jak `map f`, dla każdej konkretnej funkcji `f` i jej inlining, a następnie kontrola rekurencji (z wykorzystaniem silnie spójnych składowych grafu wywołań, SCC) dla funkcji używanych wewnątrz operacji map na tensorach.
- **Let-floating i rekurencja ogonowa:** przenoszenie leniwych wiązań do gałęzi, które z nich korzystają, oraz zamiana rekurencyjnych wywołań ogonowych na pętle (`scf.while`).

#### Region formation
Program jest przekształcany w graf przepływu sterowania (CFG) na poziomie hosta, którego węzłami są **grafy DAG czystych, ścisłych (strict) i nierekurencyjnych obliczeń**. Każdy DAG jest wydzielany do osobnej funkcji-kernela. Nie jest to jednak bezwzględnie konieczne — w przypadku dużych składowych DAG można rozważyć heurystyki ich podziału. Istotnym problemem jest przy tym konieczność synchronizacji alokacji pamięci pomiędzy kolejnymi wywołaniami kerneli DAG, nawet przy zastosowaniu alokatora na poziomie runtime, korzystającego z wcześniej zaalokowanej puli sterownika CUDA.

Granice regionów są wyznaczane w następujących miejscach:
- instrukcje `if`, których warunek jest znany dopiero w czasie wykonania,
- wywołania funkcji rekurencyjnych,
- operacje IO (łańcuch world tokenów).

Pass ten jest uruchamiany na późnym etapie, po specjalizacji i inliningu, tak aby grafy DAG były możliwie największe.

*Uwaga (poza zakresem MVP)* — na tym etapie można dodawać adnotacje (zapisywane następnie w ABI `funcy::tensor<>`) wykorzystywane do wykonania spekulatywnego. Mechanizm ten może zostać zrealizowany przez osobny wątek zarządzany przez runtime, który obserwuje główny potok wykonania i przewiduje, które tensory mogą być potrzebne w przyszłości. W przypadku takiego wykrycia wątek sprawdza obciążenie sprzętu i zleca obliczenie. Kernel DAG zależny od danego tensora może wówczas w momencie uruchomienia stwierdzić, że materializacja tego tensora jest już w toku, i oczekiwać na jej zakończenie. Prowadzi to do w dużym stopniu asynchronicznego potoku wykonania, co stanowi naturalny kierunek rozwoju backendu.

#### Lowering i generowanie kodu

- **funcy do std:** ścisły, otypowany kod jest konwertowany do dialektów `func`/`arith`/`scf`, a tensorowe funkcje wbudowane są obniżane do nazwanych operacji `linalg` lub do `linalg.generic` działających na wartościach typu `tensor` (semantyka wartościowa).
- **Optymalizacje tensorowe:** element-wise fusion producentów i konsumentów `linalg`, tiling oraz One-Shot Bufferization (z wykorzystaniem informacji o liniowości wynikającej z adnotacji użycia `1` w celu realizacji aktualizacji w miejscu — in-place).
- **Ścieżka CPU:** `linalg` do `vector` do `scf`/`cf` do dialektu LLVM do LLVM IR, przy czym szerokość wektora jest dobierana do docelowego procesora (AVX-512). W celach porównawczych utrzymywana jest również wersja skalarna (z wyłączoną wektoryzacją).
- **Ścieżka GPU:** `linalg` do pętli równoległych do dialektu `gpu` (kernel outlining) do NVVM do cubin/PTX, osadzanego w pliku wykonywalnym hosta; obejmuje także uruchamianie kerneli po stronie hosta oraz transfery danych pomiędzy hostem a urządzeniem.
- **funcy do runtime:** pozostałe konstrukcje leniwe i wyższego rzędu (thunki, częściowe aplikacje, konstruktory, CAF-y, wywołania nieznanych funkcji) są obniżane do dialektu LLVM oraz wywołań biblioteki `libfuncyrt`.
- **Emisja:** LLVM IR jest tłumaczony do pliku obiektowego i linkowany z `libfuncyrt` (oraz z CUDA runtime w przypadku platformy GPU).

#### Biblioteka uruchomieniowa (`libfuncyrt`)

Niewielka biblioteka napisana w C/C++, udostępniająca interfejs C ABI i wywoływana przez wygenerowany kod. Odpowiada ona za:
- punkt wejścia programu i zarządzanie jego cyklem życia,
- obiekty na stercie (thunki, domknięcia, wartości ADT),
- alokację buforów tensorów i zliczanie referencji,
- transfery danych między hostem a urządzeniem oraz uruchamianie kerneli (z wykorzystaniem wrapperów CUDA runtime dostępnych w MLIR),
- operacje IO (wypisywanie wartości prostych, łańcuchów znaków i tensorów),
- raportowanie błędów czasu wykonania.

### 1.2 Projekt modułów: interfejsy, zależności, warstwy

Backend jest implementowany w języku C++ z wykorzystaniem MLIR/LLVM, a jego struktura odpowiada układowi stosowanemu w projektach MLIR rozwijanych poza głównym repozytorium (out-of-tree):

| Moduł           | Lokalizacja                      | Odpowiedzialność                                                          |
| :-------------- | :------------------------------- | :------------------------------------------------------------------------ |
| `hir`           | `include/funcy/hir`, `lib/hir`   | AST HIR, parser JSON, weryfikator, printer, tabela funkcji wbudowanych    |
| `dialects`      | `dialects/funcy`                 | dialekt `funcy`: typy i operacje (ODS / TableGen)                         |
| `conversions`   | `conversions/`                   | importer `hirToFuncy`, konwersje `FuncyToStd` i `FuncyToRuntime`          |
| `transforms`    | `transforms/`                    | passy optymalizacyjne dla `funcy` i `linalg`                              |
| `pipelines`     | `pipelines/`                     | nazwane potoki passów (`cpu`, `gpu`, `debug`)                             |
| `targets`       | `targets/`                       | opcje platform docelowych, emisja LLVM IR, pliki obiektowe                |
| `runtime`       | `runtime/`                       | `libfuncyrt`, niezależna od MLIR/LLVM                                     |
| `tools`         | `tools/`                         | `funcy-compile` (driver), `funcy-opt` (narzędzie do testowania passów)    |

Zależności są skierowane wyłącznie w dół hierarchii. Każdy katalog stanowi odrębną bibliotekę CMake, co wymusza zachowanie podziału na warstwy (repozytorium ma już taką strukturę).

Zasady projektowe:
1. **Każdy lowering jest passem MLIR** zadeklarowanym w `Passes.td` i możliwym do niezależnego przetestowania za pomocą `funcy-opt`. Jedynym wyjątkiem jest importer, zrealizowany jako funkcja (`importProgram(const hir::Program &, MLIRContext &)`), ponieważ jego wejściem nie jest MLIR (wzorzec zaczerpnięty z przykładu toy w MLIR).
2. **Konwersje korzystają z infrastruktury wzorców MLIR** (`RewritePatternSet` + `ConversionTarget` + `TypeConverter`) i udostępniają funkcje `populateXxxPatterns(...)`, dzięki czemu potoki CPU i GPU współdzielą te same wzorce.
3. **Kolejność passów jest ustalana wyłącznie w potokach (pipelines).** Driver `funcy-opt` oraz testy uruchamiają te same zarejestrowane potoki.
4. **Jedna tabela funkcji wbudowanych** (`hir/Builtins.def`: nazwa, liczba argumentów, sygnatura, rodzaj loweringu), wspólna dla weryfikatora, inferencji typów i loweringów.
5. **Jeden nagłówek ABI runtime** (`runtime/funcy_rt.h`), któremu po stronie kompilatora odpowiada tabela deklaracji funkcji runtime.

### 1.3 Opis głównych komponentów

#### Dialekt `funcy`

Dialekt zawiera wyłącznie te elementy, których nie można wyrazić za pomocą dialektów standardowych:

| Typ                   | Znaczenie                                               | Obniżany do                       |
| :-------------------- | :------------------------------------------------------ | :-------------------------------- |
| `!funcy.lazy<T>`      | wartość typu `T`, być może jeszcze nieobliczona (thunk) | `!llvm.ptr` do obiektu na stercie |
| `!funcy.data<"Name">` | obliczona wartość ADT (tag + pola)                      | `!llvm.ptr` lub `i32` dla enumów  |
| `!funcy.fn`           | wartość funkcyjna (funkcja globalna lub PAP)            | `!llvm.ptr` do closure            |
| `!funcy.world`        | token stanu IO                                          | brak reprezentacji (usuwany)      |

Główne operacje:
- `funcy.func`,
- `funcy.caf` / `funcy.caf_ref`,
- `funcy.thunk` / `funcy.force` / `funcy.ready`,
- `funcy.call` (pełne wywołanie znanej funkcji),
- `funcy.pap` (częściowa aplikacja),
- `funcy.apply` (wywołanie nieznanej funkcji),
- `funcy.pack` / `funcy.match` (konstruktory i analiza przypadków),
- `funcy.error`.

Czystość jest wyrażana za pomocą traitów MLIR: `Pure` dla operacji tworzących wartości oraz `NoMemoryEffect` + `NotSpeculatable` dla operacji, których obliczenie może się nie zakończyć. Adnotacje użycia są przechowywane jako atrybuty wiązań (binders).

### 1.5 Wizja interfejsu użytkownika
Backend udostępnia wyłącznie interfejs wiersza poleceń. Standardowo jest on wywoływany za pośrednictwem drivera `funcyc`, który uruchamia frontend i backend:

```
funcyc program.fl [--target=cpu|gpu] [-O0..3] [--emit=ir|mlir|llvm] -o program
```

Narzędzia backendu mogą być również używane bezpośrednio:

```
funcy-compile program.ir.json [--target=cpu|gpu] [-O0..3] [--emit=hir|mlir|llvm|obj|exe]
              [--print-ir-after-all] -o program
funcy-opt input.mlir --<pass-name> ...        # uruchamianie pojedynczych passów (rozwój / testy)
```

Błędy są raportowane w postaci diagnostyk MLIR w formacie `<location>: error: <message>`, gdzie lokalizacją jest ścieżka JSON do błędnego węzła HIR (a w przyszłości, gdy frontend zacznie ją dostarczać, również pozycja w kodzie źródłowym).

### 1.6 Interfejsy zewnętrzne

| Interfejs              | Standard / format                                                       |
| :--------------------- | :---------------------------------------------------------------------- |
| Wejście                | HIR w formacie JSON, opisany w `ir-design.md`                           |
| Reprezentacja pośrednia | MLIR w formacie tekstowym / bytecode, LLVM IR                          |
| Wyjście                | pliki obiektowe ELF i pliki wykonywalne (Linux x86-64)                  |
| Kod GPU                | NVIDIA PTX / cubin generowany przez NVVM, cel określany wersją SM       |
| ABI runtime            | C ABI (`extern "C"`, typy o stałej szerokości)                          |
| Układ pamięci tensorów | układ deskryptora memref z MLIR, wspólny dla kerneli i runtime          |
| Testy                  | LLVM `lit` + `FileCheck`, GoogleTest dla testów jednostkowych           |

---

## 2. Uzasadnienie wyboru technologii

| Moduł / komponent                   | Wybrana technologia                       | Rozważane alternatywy                                | Uzasadnienie i kompromisy                                                                                                                                                                                                                                     |
| :---------------------------------- | :---------------------------------------- | :--------------------------------------------------- | :------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| **IR / infrastruktura kompilatora** | **MLIR (ustalona wersja LLVM)**           | Bezpośrednie generowanie LLVM IR, TVM, XLA/StableHLO | Wielopoziomowa reprezentacja pośrednia: jedna infrastruktura dla optymalizacji funkcyjnych, fuzji operacji tensorowych (`linalg`), bufferization oraz generowania kodu na CPU i GPU. Koszt: wysoki próg wejścia i niestabilne API C++ (stąd ustalona wersja). |
| **Język implementacji**             | **C++17/20**                              | Rust (z bindingami do C API MLIR)                    | Jedynie API C++ MLIR jest kompletne (ODS/TableGen, przepisywanie wzorców, infrastruktura passów). Frontend pozostaje w języku Rust, a granica w postaci formatu JSON rozdziela obie części.                                                                   |
| **Własny dialekt**                  | **dialekt `funcy` (ODS / TableGen)**      | Bezpośredni import do `func`/`arith`                 | Leniwość, częściowa aplikacja, typy ADT i efekty pozostają jawne, dzięki czemu optymalizacje operują bezpośrednio na IR, bez konieczności ponownego wyprowadzania tych własności. Koszt: konieczność utrzymania własnych operacji, weryfikatorów i konwersji. |
| **Operacje tensorowe**              | **`linalg` + `tensor`**                   | Kernele pisane ręcznie, wywołania BLAS               | Dostępne w MLIR element-wise fusion, tiling i wektoryzacja; fuzja grafów DAG jest głównym źródłem oczekiwanego przyspieszenia.                                                                                                                                |
| **Generowanie kodu CPU**            | **`vector` z MLIR do LLVM (AVX-512)**     | Wyłącznie automatyczna wektoryzacja LLVM             | Jawna wektoryzacja specjalizowana względem kształtów; wersja skalarna jest utrzymywana w celach porównawczych.                                                                                                                                                |
| **Generowanie kodu GPU**            | **`gpu` z MLIR + NVVM (CUDA)**            | Triton, CUDA pisana ręcznie, ROCm                    | Potok wspólny ze ścieżką CPU aż do poziomu `linalg`; dostępny sprzęt to NVIDIA (RTX 4050). Obsługa innych producentów może zostać dodana w postaci odrębnych ścieżek loweringu.                                                                               |
| **Format przekazania (handoff)**    | **JSON**                                  | Protocol Buffers, bytecode MLIR, FlatBuffers         | Format czytelny dla człowieka, łatwy do generowania w języku Rust (`serde`) i do debugowania. Koszt: wolniejsze parsowanie, nieistotne przy przewidywanych rozmiarach programów.                                                                              |
| **Biblioteka runtime**              | **C/C++ z C ABI, bez zależności od MLIR** | Interpreter, środowisko zarządzane                   | Niewielka i przenośna; wywoływana bezpośrednio z wygenerowanego kodu; wykorzystuje wrappery CUDA runtime z MLIR.                                                                                                                                              |
| **Budowanie i testy**               | **CMake + lit/FileCheck + GoogleTest**    | Bazel, własne skrypty testowe                        | Standard w projektach MLIR rozwijanych poza głównym repozytorium; każdy pass jest testowany niezależnie na plikach `.mlir`.                                                                                                                                   |

---

## 3. Kontrakt IR

Kontrakt wejściowy (handoff IR) został opisany w `ir-design.md`. ABI runtime zostanie zdefiniowane w pojedynczym nagłówku C, `funcy_rt.h` (planowanym, jeszcze nieobecnym w repozytorium).

---

**Podpis opiekuna (akceptacja architektury):** ............................................ **Data:** 05.11.2026
