# Dokument Etapu 1: Specyfikacja wymagań i zakres projektu

**Projekt dyplomowy inżynierski - Wydział Matematyki i Nauk Informacyjnych (MiNI), PW**

---

## 1. Metadane dokumentu i historia zmian

|    Wersja    |    Data    |         Autor         | Opis zmiany                                                  |
| :-----------: | :--------: | :-------------------: | :----------------------------------------------------------- |
| **1.0** | 17.10.2026 | ayopierre, ginup4 | Wersja bazowa, oparta na uzgodnionym projekcie wysokopoziomowym (`docs/README.md`) |
| **1.1** | 21.10.2026 | ayopierre | Sekcja 4 przepisana z historyjek użytkownika na wymagania funkcjonalne na poziomie języka |
| **1.2** | 21.10.2026 | ayopierre | Doprecyzowanie wymagań funkcjonalnych (rekurencja ograniczona, szablony kształtów, `*` / `.*`, tensory zagnieżdżone), dodanie przykładów składni, weryfikacja progów NFR |
| **1.3** | 21.10.2026 | ayopierre | Uproszczenie warunków benchmarków; punkt odniesienia w C to prosty, ale w pełni zoptymalizowany (automatycznie wektoryzowany) kod |
| **1.4** | 21.10.2026 | ayopierre | Usunięcie wymagania poprawności numerycznej (NFR-05) i sekcji tolerancji numerycznej |

* **Tytuł projektu:** *Funcylang: Projekt i implementacja języka funkcyjnego do operacji na tensorach z wielopoziomową reprezentacją pośrednią (IR) i modułowym generowaniem kodu dla architektur CPU i GPU*
* **Autorzy:** ayopierre - Mikołaj Matałowski (backend, środowisko uruchomieniowe, ewaluacja), ginup4 - Wiktor Pańczak (frontend, system typów, narzędzia).
* **Promotor:** mgr inż. Paweł Sobótka
* **Szczegółowy projekt techniczny:** [`overview.md`](../technical/overview.md) (w przygotowaniu, jeszcze nieudostępniony w repozytorium)

---

## 2. Jednozdaniowe sformułowanie problemu inżynierskiego / badawczego

> *"Celem projektu jest zaprojektowanie i zaimplementowanie statycznie typowanego, podobnego do Haskella języka funkcyjnego z wbudowanymi tensorami o statycznych kształtach, którego kompilator grupuje czyste wyrażenia tensorowe w grafy przepływu danych i obniża je poprzez MLIR do zwektoryzowanego kodu CPU oraz kerneli CUDA na GPU, tak aby wielooperacyjne programy tensorowe napisane w funcylang działały szybciej niż równoważny, ręcznie napisany kod C skompilowany z `-O3` na CPU"*

---

## 3. Zakres projektu: MVP a przyszłe prace (zarządzanie zakresem)

### 3.1. Minimalny produkt (MVP - zakres zaliczeniowy)

1. **Frontend (Rust).** Parser składni podobnej do Haskella, wrażliwej na wcięcia (funkcje, lambdy, `let`, `if`, dopasowanie wzorców, algebraiczne typy danych, `newtype`, aliasy typów, operatory infiksowe definiowane przez użytkownika). Kontroler typów Hindleya-Milnera rozszerzony o wbudowane typy tensorowe o **statycznych kształtach** i **szablonach kształtów**, zgłaszający niezgodności kształtów w czasie kompilacji.
2. **Typy prymitywne.** Typy elementów `f32`, `f64`, `i32`, `bool`, a także `char` i zwykłe łańcuchy znaków, z jawnym rzutowaniem między typami liczbowymi. Tensory dowolnego rzędu (w tym rzędu 0) o elementach typów liczbowych/logicznych oraz tensory tensorów.
3. **Efekty i IO.** Monadyczne IO, w którym kod z efektami ubocznymi jest jawnie sekwencjonowany i oddzielony od kodu czystego. Wbudowana operacja wyświetlania/wypisywania dla każdego typu prymitywnego oraz dla tensorów typów prymitywnych.
4. **Programy wieloplikowe.** Prosty mechanizm importu działający jak nagłówki w C (deklaracje z importowanego pliku stają się widoczne). Brak systemu modułów. Niewielka biblioteka standardowa (np. `sum`, `minimum`, `maximum`, `any`, `all`) napisana w funcylang i importowana w ten sam sposób.
5. **Analiza rekurencji.** Zawsze kończąca się statyczna analiza, która odrzuca z błędem kompilacji każdą funkcję używaną w obliczeniach przepływu danych (`map`, `emap`, `zipWith`, `fold`, `generate`), jeśli zawiera ona rekurencję **nieograniczoną**. Rekurencja ograniczona jest rozwijana w czasie kompilacji.
6. **IR frontend → backend.** Zdefiniowana, wersjonowana reprezentacja pośrednia w formacie JSON (opisana w [`ir-design.md`](../technical/ir-design.md)), przenosząca do backendu typowane, czyste wyrażenia oraz strukturę sterowania programu.
7. **Wyodrębnianie przepływu danych (backend).** Podział programu na **graf przepływu sterowania, którego węzły zawierają DAG-i** czystych obliczeń tensorowych. DAG-i są możliwie największe. Granice regionów wyznaczają instrukcje warunkowe zależne od wartości w czasie wykonania, rekurencja nieograniczona oraz IO.
8. **Generowanie kodu w MLIR** dla zestawu wbudowanych operacji tensorowych (sekcja 4.3, zob. też [`overview.md` §5](../technical/overview.md#5-tensor-intrinsics) - w przygotowaniu, jeszcze niedostępne w repozytorium):
   * **CPU:** `linalg` → `vector` → LLVM, z użyciem AVX-512, jeśli host je obsługuje.
   * **GPU:** jedna architektura: NVIDIA, poprzez ścieżkę MLIR `gpu` → `nvvm` (PTX/cubin).
9. **Środowisko uruchomieniowe (runtime).** Przepływ sterowania, przechodzenie po CFG oraz kod hosta są generowane jako zwykłe LLVM IR (nie są interpretowane). Są one linkowane z minimalną biblioteką uruchomieniową w C++, która zapewnia zarządzanie pamięcią (alokację, zwalnianie, pamięci podręczne wartości leniwych), transfery host↔urządzenie, uruchamianie kerneli oraz prymitywy IO.
10. **CLI.** Pojedyncze polecenie (dopuszczalny jest skrypt powłoki), które wykonuje wszystkie etapy kompilacji i tworzy natywny plik wykonywalny: `funcyc program.fl --target=cpu|gpu -o program`.
11. **Ewaluacja.** Testy wydajnościowe (benchmarki) porównujące funcylang z prostym kodem C zoptymalizowanym przez kompilator (z automatyczną wektoryzacją) oraz z NumPy i PyTorch, na obciążeniach typu matmul i wielooperacyjnych obliczeniach tensorowych. Wyniki dla CPU i konsumenckiego GPU (RTX 4050).

### 3.2. Poza zakresem (przyszłe prace)

1. **Wykonywanie spekulatywne** bloków grafu przepływu sterowania, oparte na statystykach z czasu wykonania i wolnych zasobach sprzętowych.
2. **Interoperacyjność z C/C++**: wywołania zewnętrzne traktowane jako operacje z efektami, analogicznie do IO.
3. Obsługa **Language Server Protocol (LSP)** dla edytorów.
4. **Kolejne platformy sprzętowe**: GPU AMD (ROCm/ROCDL) oraz **generowanie HDL**, w którym węzły CFG stają się blokami sprzętowymi komunikującymi się przez kolejki FIFO.
5. **Automatyczne różniczkowanie w trybie w przód** za pomocą liczb dualnych dla wbudowanych operacji tensorowych.
6. **Wymiary symboliczne i dynamiczne**: arytmetyka na parametrach szablonów kształtów (np. `[n * m]`) oraz kształty znane dopiero w czasie wykonania.
7. **Tensory o elementach typów zdefiniowanych przez użytkownika**, z funkcjami wyświetlania dostarczanymi przez programistę.
8. **Rekurencja nieograniczona w funkcjach przepływu danych**: zastąpienie błędu kompilacji z MVP ostrzeżeniem oraz niezoptymalizowaną ścieżką zapasową na CPU.
9. **Klasy typów i szablony typów elementów** (jedna funkcja dla tensorów `f32` i `f64`).
10. **Zaawansowany dostęp do elementów**: wycinanie (slicing), konkatenacja i łączenie (stacking) tensorów.

---

## 4. Wymagania funkcjonalne

> **Uwaga:** Składnia wzoruje się na Haskellu (wrażliwość na wcięcia, sygnatury typów `::`, lambdy `\x ->`, notacja
> `do`). Poniższe fragmenty kodu pokazują zamierzoną składnię. Nazwy operacji wbudowanych mogą jeszcze ulec zmianie
> w dokumentacji języka.

Każde wymaganie jest sformułowane jako własność języka lub jego kompilatora, po której następują kryteria akceptacji
możliwe do sprawdzenia programem testowym. O ile nie zaznaczono inaczej, „błąd kompilacji” oznacza, że plik wykonywalny
nie zostaje utworzony, kompilator kończy działanie z niezerowym kodem, a komunikat diagnostyczny spełnia NFR-07.

### 4.1. Rdzeń języka

#### **FR-01: Składnia podobna do Haskella**

* **Wymaganie:** Wzorcem składni jest Haskell: definicje najwyższego poziomu wrażliwe na wcięcia, opcjonalne sygnatury
  typów, lambdy, wiązania `let` / `where`, wyrażenia `if`, dopasowanie wzorców, algebraiczne typy danych, `newtype`,
  aliasy typów oraz operatory infiksowe definiowane przez użytkownika.

```haskell
data Shape = Circle f64 | Rect f64 f64

area :: Shape -> f64
area (Circle r) = 3.14159 * r * r
area (Rect w h) = w * h

clamp lo hi x = if x < lo then lo else if x > hi then hi else x
```

* **Kryteria akceptacji:**
  * Program testowy wykorzystujący każdą z wymienionych konstrukcji kompiluje się i daje oczekiwany wynik.
  * Program niepoprawny składniowo jest odrzucany z błędem kompilacji wskazującym błędny token.

#### **FR-02: Statyczne typowanie z wnioskowaniem typów**

* **Wymaganie:** Każde wyrażenie ma typ znany w czasie kompilacji. Typy są wnioskowane (Hindley-Milner z polimorfizmem
  `let`), więc sygnatury typów są opcjonalne; jeśli zostaną podane, są sprawdzane względem typu wywnioskowanego. Język
  nie ma klas typów: operatory wbudowane (`+`, `==`, `print`, ...) są przeciążone dla typów prymitywnych i tensorowych
  bezpośrednio przez kontroler typów.
* **Kryteria akceptacji:**
  * Program bez żadnych sygnatur typów kompiluje się, jeśli jest poprawnie otypowany (np. typ `clamp` powyżej zostaje
    wywnioskowany).
  * Zastosowanie funkcji do argumentu niewłaściwego typu (np. `f32` tam, gdzie oczekiwany jest `bool`) jest błędem
    kompilacji pokazującym typ oczekiwany i faktyczny.
  * Żaden program zaakceptowany przez kontroler typów nie kończy się w czasie wykonania błędem typu.

#### **FR-03: Typy prymitywne i rzutowanie**

* **Wymaganie:** Język zapewnia typy skalarne `f32`, `f64`, `i32` i `bool`, a także `char` i łańcuchy znaków, wraz ze
  standardowymi operatorami arytmetycznymi, porównania i logicznymi. Konwersje między typami liczbowymi są jawne
  (wbudowane funkcje rzutowania); nie ma konwersji niejawnych. Rzutowanie działa na skalarach oraz, element po
  elemencie, na tensorach.

```haskell
half :: i32 -> f64
half n = toF64 n / 2.0
```

* **Kryteria akceptacji:**
  * Każdy operator dla każdego odpowiedniego typu skalarnego daje ten sam wynik co równoważne wyrażenie w C.
  * `toF64 (3 :: i32)` daje `3.0`; `toI32 (2.7 :: f32)` obcina w stronę zera, jak w C.
  * Użycie operandów `i32` i `f64` bez rzutowania (`n / 2.0`) jest błędem kompilacji.

#### **FR-04: Niemutowalne wartości**

* **Wymaganie:** Wszystkie wiązania są niemutowalne (każda nazwa jest przypisywana dokładnie raz, w postaci SSA). Język
  nie ma zmiennych mutowalnych ani modyfikacji tensorów w miejscu; każda operacja tensorowa zwraca nową wartość.
* **Kryteria akceptacji:** Ponowne związanie nazwy w tym samym zasięgu jest błędem kompilacji; przesłonięcie
  w zagnieżdżonym `let` jest dozwolone i nie wpływa na wiązanie zewnętrzne.

### 4.2. Typy tensorowe

#### **FR-05: Typ tensorowy o statycznych kształtach**

* **Wymaganie:** Język ma wbudowany typ `Tensor e [d₁, …, dₙ]`. Typ elementu `e` to `f32`, `f64`, `i32`, `bool` lub inny
  typ tensorowy (tensory tensorów). Kształt jest listą dodatnich stałych czasu kompilacji dowolnego rzędu `n ≥ 0`;
  `Tensor e []` to tensor rzędu 0 zawierający dokładnie jeden element. Dwa typy tensorowe są równe tylko wtedy, gdy mają
  równe typy elementów i równe kształty. Kształt podaje się przy deklaracji tensora; kształty wszystkich dalszych wyrażeń
  są wnioskowane.

```haskell
weights :: Tensor f32 [2, 3]
weights = [[1.0, 2.0, 3.0],
           [4.0, 5.0, 6.0]]

scaled = weights .* 2.0            -- wywnioskowany typ: Tensor f32 [2, 3]

rows :: Tensor (Tensor f32 [3]) [2]   -- tensor złożony z 2 tensorów po 3 elementy
rows = map (\x -> fill @[3] x) (fill @[2] 1.0)
```

* **Kryteria akceptacji:**
  * Funkcja o sygnaturze `Tensor f32 [512, 256] -> Tensor f32 [512, 256]` przyjmuje `Tensor f32 [512, 256]`, a odrzuca
    `Tensor f32 [256, 512]` lub `Tensor f64 [512, 256]` z błędem kompilacji.
  * W programie, w którym adnotacje mają tylko tensory wejściowe, każde wyrażenie pośrednie otrzymuje konkretny kształt.
  * `map` po tensorze z funkcją zwracającą tensor tworzy tensor zagnieżdżony (`Tensor (Tensor f32 [3]) [2]`), który
    można wypisać i przekazać do kolejnych wywołań `map`.
  * Każdy błąd kompilacji dotyczący typów tensorowych wypisuje pełne kształty tensorów, których dotyczy.

#### **FR-06: Szablony kształtów**

* **Wymaganie:** Funkcję można napisać raz dla wielu kształtów, używając parametrów kształtu (nazw pisanych małą
  literą wewnątrz kształtu). Parametry kształtu są wiązane w czasie kompilacji w każdym miejscu wywołania: przez
  wnioskowanie z typów argumentów albo jawnie za pomocą `@[…]`. Parametr kształtu jest nazwą lub stałą; nie może być
  wyrażeniem (`[n + 1]` i `[n * m]` są niedozwolone). Każda odrębna instancja jest kompilowana osobno. Szablony po
  typach elementów nie wchodzą w zakres MVP.

```haskell
relu :: Tensor f32 [n, m] -> Tensor f32 [n, m]
relu t = map (\x -> if x > 0.0 then x else 0.0) t

a = relu weights                        -- n = 2, m = 3 (wywnioskowane)
z = zeros @[4, 4] :: Tensor f32 [4, 4]  -- jawny argument kształtu
```

* **Kryteria akceptacji:**
  * `relu` zastosowane w tym samym programie do `Tensor f32 [2, 3]` i do `Tensor f32 [128, 64]` kompiluje się, a oba
    wyniki są poprawne.
  * Sygnatura `Tensor f32 [n, n] -> …` zastosowana do `Tensor f32 [2, 3]` jest błędem kompilacji pokazującym sprzeczne
    wiązania `n`.
  * Kształt zawierający wyrażenie arytmetyczne jest błędem kompilacji (składniowym).

#### **FR-07: Tworzenie tensorów**

* **Wymaganie:** Tensory można tworzyć z literałów (zagnieżdżonych `[…]`) oraz za pomocą wbudowanych konstruktorów
  `fill`, `zeros`, `ones`, `iota` (kolejne liczby całkowite w tensorze rzędu 1) i `generate` (wartość obliczana z każdego
  indeksu). W kodzie IO tensory można też wczytać z pliku lub ze standardowego wejścia. Nawiasy kwadratowe są
  zarezerwowane dla tensorów; ewentualny typ listowy używa innej notacji.

```haskell
a = fill @[3, 3] 7.0                           -- wszystkie elementy równe 7.0
i = iota @[5] :: Tensor i32 [5]                -- [0, 1, 2, 3, 4]
eye = generate @[3, 3] (\(r, c) -> if r == c then 1.0 else 0.0)

main = do
  t <- readTensor "input.txt" :: IO (Tensor f32 [128, 128])
  print (t .* 2.0)
```

* **Kryteria akceptacji:**
  * Każdy konstruktor tworzy oczekiwane wartości i typ; wypisany wynik jest zgodny ze specyfikacją.
  * Literał, którego zagnieżdżenie lub długości wierszy nie zgadzają się z zadeklarowanym kształtem, jest błędem
    kompilacji.
  * Wczytanie pliku, którego zawartość nie odpowiada zadeklarowanemu kształtowi, jest błędem czasu wykonania
    z czytelnym komunikatem.

### 4.3. Operacje tensorowe

#### **FR-08: Operacje element po elemencie**

* **Wymaganie:** Dwa tensory o tym samym typie elementu i tym samym kształcie można łączyć element po elemencie
  operatorami `+`, `-`, `.*` (iloczyn Hadamarda), `./` (dzielenie) oraz porównaniami `.==`, `./=`, `.<`, `.<=`, `.>`,
  `.>=` (zwracającymi `Tensor bool` o tym samym kształcie). `zipWith f a b` łączy dwa tensory o tym samym kształcie
  dowolną funkcją `f`. Operand skalarny jest traktowany jak tensor o kształcie `[1]` i łączony z każdym elementem
  drugiego operandu. Żadne inne rozgłaszanie (broadcasting) nie jest wykonywane.

```haskell
c = a + b          -- suma element po elemencie
h = a .* b         -- iloczyn Hadamarda
m = a .> b         -- Tensor bool o tym samym kształcie
s = a .* 0.5       -- skalar zastosowany do każdego elementu
d = zipWith (\x y -> x * x + y) a b
```

* **Kryteria akceptacji:**
  * Dla `a, b : Tensor f32 [4, 4]` każdy element `a + b`, `a .* b` i `zipWith f a b` jest równy wynikowi operacji
    skalarnej na odpowiadających sobie elementach.
  * `a + 1.0` dodaje `1.0` do każdego elementu.
  * Łączenie tensorów o różnych kształtach (np. `[4, 4]` z `[4]`) lub różnych typach elementów jest błędem kompilacji.

#### **FR-09: Mnożenie tensorów**

* **Wymaganie:** `a * b` to mnożenie tensorów: kontrakcja ostatniej osi `a` z pierwszą osią `b`
  (`Tensor e [a…, k] -> Tensor e [k, b…] -> Tensor e [a…, b…]`). Dla operandów rzędu 2 jest to mnożenie macierzy, a dla
  operandów rzędu 1 - iloczyn skalarny (wynik rzędu 0). Postać ogólna `contract @[osie a] @[osie b] a b` wykonuje
  kontrakcję po dowolnej liczbie wybranych par osi; z pustymi listami osi jest to iloczyn zewnętrzny. Kształty wyników
  są obliczane przez kontroler typów.

```haskell
x :: Tensor f32 [512, 256]
w :: Tensor f32 [256, 128]
y = x * w                                   -- Tensor f32 [512, 128]

q = contract @[1, 2] @[0, 1] p r            -- p : [4, 5, 6], r : [5, 6, 7]  =>  [4, 7]
```

* **Kryteria akceptacji:**
  * `x * w` powyżej ma typ `Tensor f32 [512, 128]`, a jego wartości zgadzają się z wynikiem referencyjnym NumPy
    `matmul` z dokładnością do błędów zaokrągleń.
  * Wyniki `contract` zgadzają się z `numpy.tensordot` dla tych samych osi z dokładnością do błędów zaokrągleń.
  * `x * v` dla `v : Tensor f32 [128, 128]` jest błędem kompilacji, który podaje nazwę operacji i kształty obu
    operandów.

#### **FR-10: Transpozycja**

* **Wymaganie:** `transpose` zamienia osie tensora rzędu 2 (`[m, n] -> [n, m]`) i zamienia tensor rzędu 1 w kolumnę
  (`[n] -> [n, 1]`). Postać ogólna `permute @[p₀, …, pₙ₋₁] t` zmienia kolejność osi tensora rzędu n tak, że oś `i`
  wyniku jest osią `pᵢ` wejścia.

```haskell
tT = transpose weights              -- Tensor f32 [3, 2]
u  = permute @[2, 0, 1] p           -- p : [4, 5, 6]  =>  [6, 4, 5]
```

* **Kryteria akceptacji:**
  * Dla `a : Tensor i32 [2, 3]` element `(j, i)` tensora `transpose a` jest równy elementowi `(i, j)` tensora `a`,
    a `transpose (transpose a)` jest równe `a`.
  * Wyniki `permute` zgadzają się z `numpy.transpose` dla tych samych osi.
  * Lista, która nie jest permutacją `0 … n-1`, jest błędem kompilacji.

#### **FR-11: Zmiana kształtu (reshape)**

* **Wymaganie:** `reshape` rzutuje tensor na inny kształt, potencjalnie innego rzędu, jeśli oba kształty mają tę samą
  liczbę elementów. Kolejność elementów w porządku wierszowym (row-major) zostaje zachowana. Kształt docelowy pochodzi
  z adnotacji typu lub jawnego argumentu `@[…]`.

```haskell
v = reshape @[6] weights            -- Tensor f32 [6]
s = reshape @[] (fill @[1] 3.0)     -- tensor rzędu 0
```

* **Kryteria akceptacji:**
  * Zmiana kształtu `Tensor f32 [2, 3, 4]` na `[6, 4]` lub `[24]` kompiluje się, a sekwencja elementów w porządku
    wierszowym pozostaje niezmieniona.
  * Zmiana kształtu `Tensor f32 [2, 3]` na `[4, 2]` (6 ≠ 8 elementów) jest błędem kompilacji pokazującym oba kształty
    i obie liczby elementów.

#### **FR-12: Map**

* **Wymaganie:** `map f t` stosuje funkcję `f : a -> b` do każdego elementu `t : Tensor a s` i zwraca `Tensor b s`
  o tym samym kształcie. `f` może być funkcją nazwaną, lambdą lub funkcją częściowo zaaplikowaną i może zmieniać typ
  elementu (w tym zwracać tensor). Poszczególne zastosowania są niezależne, więc kompilator może wykonywać je
  równolegle. `f` podlega FR-17.

```haskell
layer :: Tensor f32 [512, 256] -> Tensor f32 [256, 128] -> Tensor f32 [512, 128]
layer x w = map relu1 (x * w)
  where relu1 v = if v > 0.0 then v else 0.0
```

* **Kryteria akceptacji:**
  * `map (\x -> x * 2.0) t` podwaja każdy element `t`.
  * `map (\x -> x > 0.0) t` dla `Tensor f32 [4, 4]` ma typ `Tensor bool [4, 4]`.
  * `layer` kompiluje się dla obu platform docelowych, a jego wynik zgadza się z wynikiem referencyjnym z NumPy
    z dokładnością do błędów zaokrągleń.

#### **FR-13: Map wyliczeniowy (enumerable map)**

* **Wymaganie:** `emap f t` stosuje `f` do każdego elementu `t : Tensor a [d₁, …, dₙ]` wraz z indeksem tego elementu,
  podanym jako n-krotka wartości `i32` (po jednej składowej na oś, więc rozmiar krotki jest równy rzędowi `t`), i zwraca
  tensor o tym samym kształcie zbudowany z wyników. `f` podlega FR-17.

```haskell
diag :: Tensor i32 [n, n] -> Tensor i32 [n, n]
diag t = emap (\(i, j) x -> if i == j then x else 0) t
```

* **Kryteria akceptacji:**
  * `diag` zachowuje przekątną i zeruje wszystkie pozostałe elementy.
  * Dla tensora rzędu 3 funkcja przyjmująca indeks w postaci pary jest błędem typu w czasie kompilacji.

#### **FR-14: Redukcje**

* **Wymaganie:** Wbudowana operacja `fold f z t` redukuje wszystkie elementy `t` do jednej wartości za pomocą funkcji
  dwuargumentowej `f` i jej elementu neutralnego `z`. `f` musi być łączna, ponieważ elementy mogą być łączone
  w dowolnej kolejności i równolegle. `f` podlega FR-17. Biblioteka standardowa zapewnia `sum`, `product`, `minimum`,
  `maximum` (tensory liczbowe) oraz `any`, `all` (tensory logiczne), napisane w funcylang na bazie `fold`
  i importowane jak każdy inny plik (FR-20).

```haskell
import "std/reduce.fl"

total = sum t                -- zdefiniowane jako fold (+) 0.0
prod  = fold (*) 1.0 t       -- skalarne (*) jako funkcja łącząca
```

* **Kryteria akceptacji:**
  * Dla `t : Tensor f32 [1024, 1024]` wyrażenie `sum t` ma typ `f32` i zgadza się z wynikiem referencyjnym z NumPy
    z dokładnością do błędów zaokrągleń.
  * `fold (+) 0 t` dla `Tensor i32` jest dokładne (z zawijaniem w kodzie uzupełnień do dwóch przy przepełnieniu).
  * `any m` i `all m` dają poprawne wyniki dla `Tensor bool`.

#### **FR-15: Dostęp do elementów**

* **Wymaganie:** Pojedynczy element można odczytać po indeksie za pomocą `t ! (i₁, …, iₙ)`. Jeśli wszystkie indeksy są
  stałymi, zakres jest sprawdzany w czasie kompilacji; w przeciwnym razie - w czasie wykonania. Wycinanie,
  konkatenacja i łączenie tensorów nie wchodzą w zakres MVP.

```haskell
corner = weights ! (1, 2)           -- 6.0
```

* **Kryteria akceptacji:**
  * Indeksowanie zwraca element na podanej pozycji.
  * Stały indeks spoza zakresu jest błędem kompilacji; indeks spoza zakresu w czasie wykonania zatrzymuje program
    z komunikatem zawierającym lokalizację w kodzie źródłowym, indeks i kształt.

#### **FR-16: Składanie operacji tensorowych**

* **Wymaganie:** Wszystkie operacje tensorowe (FR-07 - FR-15) są zwykłymi czystymi funkcjami i operatorami. Można je
  dowolnie składać, częściowo aplikować, przekazywać jako argumenty i używać wewnątrz funkcji zdefiniowanych przez
  użytkownika.
* **Kryteria akceptacji:** Program łączący co najmniej trzy różne operacje tensorowe (np.
  `sum (relu (transpose a * b))`) kompiluje się, a jego wynik zgadza się z wynikiem referencyjnym z NumPy z dokładnością do błędów zaokrągleń.

### 4.4. Rekurencja w obliczeniach przepływu danych

#### **FR-17: Wyłącznie rekurencja ograniczona w funkcjach przepływu danych**

* **Wymaganie:** Każda funkcja, która staje się częścią obliczeń przepływu danych - funkcja przekazana do `map`, `emap`,
  `zipWith`, `fold` lub `generate` oraz każda funkcja przez nią wywoływana, bezpośrednio lub przechodnio - może
  zawierać wyłącznie **rekurencję ograniczoną**: rekurencję, której głębokość jest ustalona w czasie kompilacji,
  ponieważ każde wywołanie rekurencyjne zmniejsza argument będący stałą czasu kompilacji (literałem lub parametrem
  kształtu). Taka rekurencja jest w całości rozwijana. Każda inna (nieograniczona) rekurencja w funkcji przepływu
  danych, bezpośrednia lub wzajemna, jest błędem kompilacji zgłaszanym przez warstwę sprawdzania typów. Nie dotyczy to
  wartości przechwyconych spoza funkcji: są one obliczane przed uruchomieniem regionu przepływu danych.

```haskell
power :: i32 -> f32 -> f32
power 0 x = 1.0
power k x = x * power (k - 1) x

fact n = if n == 0 then 1 else n * fact (n - 1)

ok  = map (power 3) t      -- ograniczona: k = 3 jest stałą, rozwinięte do x * x * x
bad = map fact t           -- błąd: fact jest rekurencyjna w sposób nieograniczony
```

* **Kryteria akceptacji:**
  * `map fact t` jest błędem kompilacji, który wskazuje `fact`, pokazuje łańcuch wywołań rekurencyjnych (w przypadku
    rekurencji wzajemnej - cały cykl) oraz wskazuje miejsce wywołania `map`. To samo dotyczy `emap`, `zipWith`, `fold`
    i `generate`.
  * `map (power 3) t` kompiluje się i daje te same wyniki co `map (\x -> x * x * x) t`.
  * Funkcja przepływu danych wywołująca wyłącznie funkcje nierekurencyjne kompiluje się i wykonuje jako równoległy
    kernel.
  * Funkcja rekurencyjna używana wyłącznie poza przepływem danych (np. w kodzie IO lub na skalarach między operacjami
    tensorowymi) jest akceptowana.

### 4.5. Przenośność między CPU i GPU

#### **FR-18: Kod źródłowy niezależny od platformy docelowej**

* **Wymaganie:** Ten sam program źródłowy kompiluje się dla CPU i dla GPU bez żadnych zmian. Język nie ma konstrukcji,
  adnotacji, wskazówek rozmieszczenia ani pragm specyficznych dla platformy docelowej. Platforma jest wybierana
  wyłącznie flagą kompilatora `--target=cpu|gpu`.
* **Kryteria akceptacji:**
  * Każdy program z zestawu testów kompiluje się dla obu platform docelowych z tego samego, niezmienionego pliku
    źródłowego.
  * Program jest akceptowany dla `--target=gpu` wtedy i tylko wtedy, gdy jest akceptowany dla `--target=cpu`, a każdy
    odrzucony program otrzymuje te same komunikaty diagnostyczne dla obu platform.
  * Plik wykonywalny dla GPU uruchomiony na maszynie bez dostępnego urządzenia CUDA kończy działanie z czytelnym
    komunikatem błędu (a nie awarią).

### 4.6. Efekty, struktura programu i narzędzia

#### **FR-19: Punkt wejścia i monadyczne IO**

* **Wymaganie:** Każdy program definiuje `main`. Efekty uboczne są możliwe wyłącznie w monadycznym kodzie IO (notacja
  `do`), który jest jawnie sekwencjonowany i oddzielony od kodu czystego przez system typów; `main` ma typ `IO ()`,
  jeśli program wykonuje IO. Wbudowana operacja `print` istnieje dla każdego typu prymitywnego oraz dla tensorów typów
  prymitywnych (wypisywanych w formacie z zagnieżdżonymi nawiasami). Argumenty wiersza poleceń są dostępne w kodzie IO.

```haskell
main :: IO ()
main = do
  args <- getArgs
  print (42 :: i32)
  print "hello"
  print weights
```

* **Kryteria akceptacji:**
  * `main`, który wypisuje `i32`, `f64`, `bool`, łańcuch znaków oraz `Tensor f32 [2, 3]`, wypisuje wszystkie pięć
    wartości na standardowe wyjście w kolejności z programu.
  * Wywołanie `print` z funkcji czystej jest błędem typu w czasie kompilacji.
  * Program bez `main` jest błędem kompilacji.

#### **FR-20: Programy wieloplikowe i biblioteka standardowa**

* **Wymaganie:** Plik źródłowy może importować inny plik `.fl` za pomocą `import "ścieżka.fl"`, co czyni deklaracje
  importowanego pliku widocznymi (jak nagłówki w C). Nie ma systemu modułów. Biblioteka standardowa to zestaw plików
  `.fl` dostarczanych z kompilatorem i importowanych w ten sam sposób.
* **Kryteria akceptacji:** Jeśli `main.fl` zawiera `import "linalg.fl"`, a `linalg.fl` definiuje `relu`, to `relu`
  może być użyte w `main.fl`. Brakujący plik lub zduplikowana definicja są błędem kompilacji wraz z ich lokalizacją.

#### **FR-21: Kompilacja jednym poleceniem**

* **Wymaganie:** Jedno polecenie kompiluje program do natywnego pliku wykonywalnego:
  `funcyc program.fl --target=cpu|gpu -o program`.
* **Kryteria akceptacji:** Dla poprawnie otypowanego programu polecenie kończy działanie z kodem `0` i tworzy plik
  wykonywalny, który uruchamia się bez żadnych dodatkowych kroków.

---

## 5. Mierzalne wymagania niefunkcjonalne (NFR)

> Progi oznaczone jako *(proponowane)* są wstępnymi celami ustalonymi przez autorów. Zostaną one potwierdzone po
> pierwszych kompleksowych (end-to-end) testach wydajnościowych. Metodę pomiaru definiuje sekcja 5.1.

|        ID        | Kategoria                              | Docelowa mierzalna metryka                                                                                                                                                                                              | Metoda weryfikacji                          |
| :--------------: | :------------------------------------ | :---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | :------------------------------------------ |
| **NFR-01** | **Wydajność CPU względem C**       | Dla wielooperacyjnych obciążeń tensorowych (kilka połączonych operacji na dużych tensorach) plik wykonywalny funcylang dla CPU jest **szybszy niż** równoważna implementacja w C napisana w prosty, typowy sposób: zwykłe pętle, po jednej na operację, bez ręcznej fuzji i bez ręcznych optymalizacji. Kod C jest kompilowany z pełną optymalizacją i włączoną automatyczną wektoryzacją (`clang -O3 -march=native`). | Zestaw benchmarków (5.1) |
| **NFR-02** | **Wydajność CPU względem frameworków** | Dla tych samych obciążeń funcylang jest konkurencyjny względem NumPy i PyTorch (CPU): jego czas wykonania mieści się w granicy **2×** ich czasu *(proponowane)*. Pojedyncze duże mnożenie macierzy jest raportowane, ale nie stanowi kryterium zaliczenia, ponieważ frameworki wywołują zoptymalizowane biblioteki BLAS. | Zestaw benchmarków (5.1) |
| **NFR-03** | **Wektoryzacja**               | Generowany kod CPU wykorzystuje instrukcje SIMD (AVX-512, jeśli procesor je obsługuje). Dla obciążeń element po elemencie wersja zwektoryzowana jest mierzalnie szybsza od wersji skalarnej tego samego programu. | Zestaw benchmarków (5.1), analiza wygenerowanego kodu |
| **NFR-04** | **Wydajność GPU**             | Dla dużych obciążeń ograniczonych obliczeniami (np. mnożenie dużych tensorów, a po nim operacje element po elemencie) wersja GPU na RTX 4050 jest szybsza niż wersja funcylang dla CPU, wliczając transfery host↔urządzenie. Czas transferów jest raportowany osobno. | Zestaw benchmarków (5.1), pomiary czasu `nsys` |
| **NFR-06** | **Zatrzymywanie się kompilatora**        | Sprawdzanie typów, analiza rekurencji, tworzenie instancji szablonów kształtów i wyodrębnianie DAG-ów kończą się dla każdego wejścia: wykrywanie rekurencji nieograniczonej to liniowa analiza silnie spójnych składowych grafu wywołań, a rozwijanie rekurencji ograniczonej i tworzenie instancji szablonów zatrzymują się na stałym limicie głębokości (domyślnie 1024 *(proponowane)*) z błędem kompilacji. Żaden program z zestawu testów nie przekracza limitu czasu kompilacji w CI wynoszącego 60 s. | Przegląd projektu algorytmów, limit czasu w CI |
| **NFR-07** | **Jakość diagnostyki**         | 100% błędów składniowych, typów, kształtów i rekurencji w zestawie testów negatywnych podaje `plik:wiersz:kolumna` oraz krótki fragment błędnego kodu źródłowego. Błędy kształtów dodatkowo wypisują oba kształty. | Testy negatywne ze wzorcowym wyjściem (golden output) |
| **NFR-08** | **Odtwarzalność kompilacji**       | Dokładny commit LLVM/MLIR, wersja toolchainu Rust i wersja CUDA są zapisane w repozytorium. Czysta kompilacja zgodnie z `README.md` kończy się sukcesem na Ubuntu 24.04 LTS bez ręcznych kroków poza instalacją tych zależności. | Kompilacja na czystej maszynie / w CI |

### 5.1. Metoda pomiaru wydajności

* Wszystkie warianty (funcylang, C, NumPy, PyTorch) realizują to samo obliczenie, są uruchamiane na tej samej maszynie
  z tymi samymi danymi wejściowymi i z porównywalnymi ustawieniami (w szczególności z tą samą liczbą wątków).
* Każdy punkt odniesienia jest budowany lub uruchamiany ze standardowo włączonymi optymalizacjami; żaden nie jest
  celowo osłabiany.
* Wyniki są raportowane jako mediana z wielokrotnych uruchomień, wraz z użytym sprzętem i wersjami kompilatorów.

---

## 6. Słownik pojęć

| Pojęcie                                 | Definicja                                                                                                                                                                                                 |
| :----------------------------------- | :--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **APD (Archiwum Prac Dyplomowych)**  | Archiwum prac dyplomowych PW: oficjalny portal do składania prac, weryfikacji antyplagiatowej i archiwizacji.                                                                                         |
| **Rekurencja ograniczona (bounded recursion)** | Rekurencja, której głębokość jest ustalona w czasie kompilacji, ponieważ każde wywołanie rekurencyjne zmniejsza argument będący stałą czasu kompilacji (literałem lub parametrem kształtu). Może zostać w całości rozwinięta i jest dozwolona w funkcjach przepływu danych. |
| **Rekurencja nieograniczona (unbounded recursion)** | Każda rekurencja, która nie jest ograniczona. Wewnątrz funkcji przepływu danych jest błędem kompilacji (FR-17), a poza nimi wyznacza granicę regionu.                                  |
| **CFG (graf przepływu sterowania)**         | Graf, którego węzły są regionami obliczeń, a krawędzie - możliwymi przekazaniami sterowania. W funcylang każdy węzeł CFG zawiera DAG, a sterowanie przechodzi między węzłami na podstawie wyników DAG-ów.           |
| **DAG (skierowany graf acykliczny)**     | Reprezentacja czystego obliczenia bez przepływu sterowania. Węzły są operacjami, krawędzie - zależnościami danych.                                                                                          |
| **Wyrażenie DAG-owalne (DAGable expression)**               | Wyrażenie, które można przedstawić jako DAG: czyste, wolne od przepływu sterowania zależnego od danych i od rekurencji nieograniczonej. Funkcje przekazywane do `map`, `emap`, `zipWith`, `fold` lub `generate` muszą być DAG-owalne. |
| **Graf przepływu danych (dataflow graph)**                   | Model obliczeń, w którym operacje wykonują się, gdy tylko ich dane wejściowe są dostępne. Tutaj używany jako synonim DAG-u wewnątrz węzła CFG.                                                          |
| **MLIR**                             | Multi-Level Intermediate Representation: podprojekt LLVM i infrastruktura kompilatorowa do budowania reprezentacji pośrednich na wielu poziomach abstrakcji, połączonych przebiegami obniżającymi.                                         |
| **Dialekt (MLIR)**                   | Nazwany zbiór operacji i typów MLIR na danym poziomie abstrakcji, np. `linalg`, `vector`, `gpu`, `llvm`.                                                                                                |
| **Map wyliczeniowy (`emap`)**      | Równoległa pętla po elementach tensora, która przekazuje **zarówno indeks (jako krotkę), jak i wartość** każdego elementu do funkcji DAG-owalnej. Wyniki funkcji tworzą nowy tensor.                    |
| **Iloczyn Hadamarda (`.*`)**         | Mnożenie element po elemencie dwóch tensorów o tym samym kształcie.                                                                                                                                       |
| **Hindley-Milner (HM)**              | System typów i algorytm wnioskowania typów dla polimorficznych języków funkcyjnych. Funcylang rozszerza go o typy tensorowe niosące statyczne kształty.                                                                    |
| **Obniżanie (lowering)**                         | Tłumaczenie IR z wyższego poziomu abstrakcji na niższy, np. `linalg` → pętle → LLVM IR.                                                                                                            |
| **`linalg`**                         | Dialekt MLIR dla ustrukturyzowanych operacji algebry liniowej (`matmul`, `generic`, operacje element po elemencie), wspierający kafelkowanie (tiling), fuzję i wektoryzację.                                                           |
| **MVP (Minimum Viable Product)**     | Minimalny zakres funkcjonalny spełniający wszystkie podstawowe wymagania niezbędne do oceny i obrony projektu.                                                                                             |
| **NVVM / PTX**                       | Oparta na LLVM reprezentacja pośrednia firmy NVIDIA oraz jej wirtualny język asemblera GPU. Stanowią cel obniżania MLIR `gpu` → `nvvm`.                                                                                       |
| **Szablon kształtu (shape template)** | Funkcja, której typ zawiera parametry kształtu (np. `Tensor f32 [n, m]`). Jest instancjonowana w czasie kompilacji dla każdego konkretnego kształtu, z którym zostanie użyta.                              |
| **Statyczny kształt**                     | Kształt tensora, którego rząd i każdy wymiar są stałymi czasu kompilacji zapisanymi w typie (lub wywnioskowanymi do niego), np. `Tensor f32 [512, 256]`.                                                           |
| **Kontrakcja / mnożenie tensorów (`*`)** | Sumowanie iloczynów po parach osi dwóch tensorów. `*` wykonuje kontrakcję ostatniej osi lewego operandu z pierwszą osią prawego; dla macierzy jest to mnożenie macierzy.                          |
| **Kształt tensora**                     | Lista rozmiarów wymiarów tensora. Jej długość to rząd tensora; rząd 0 oznacza pojedynczy element.                                                                                                       |
| **Tree IR / IR przekazania (handoff IR)**             | Typowana, serializowana do JSON reprezentacja pośrednia emitowana przez frontend w Rust i konsumowana przez backend w C++/MLIR. Opisana w `ir-design.md`.                                                                              |
| **Wektoryzacja**                    | Wykonywanie jednej instrukcji na wielu elementach danych jednocześnie przy użyciu rejestrów SIMD (tutaj: AVX-512 na x86-64).                                                                                                  |

---

## 7. Wstępny rejestr ryzyk i podział ról

*(Szczegółowy rejestr ryzyk i macierz RACI są zdefiniowane w osobnych dokumentach: [`risk-register-and-contingency.md`](risk-register-and-contingency.md) oraz [`team-charter-and-raci.md`](team-charter-and-raci.md).)*

---

## 8. Formalna akceptacja promotora

* [ ] **Zatwierdzenie zakresu i MVP:** Promotor zatwierdził zakres projektu.

**Podpis promotora:** ............................................................ **Data:** ....................
