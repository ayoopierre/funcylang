# Rejestr ryzyk i plany awaryjne

**Projekt dyplomowy inżynierski - Wydział Matematyki i Nauk Informacyjnych (MiNI), PW**

---

## 1. Rejestr ryzyk projektowych i technicznych

|        ID        | Zdarzenie ryzyka                                                                                     | Prawdopodobieństwo (N/Ś/W) | Wpływ (N/Ś/W/Kryt.) |   Właściciel   | Strategia łagodzenia                                                                                                                                                                                          |
| :--------------: | :--------------------------------------------------------------------------------------------- | :----------------: | :-----------------: | :-------: | :----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **RSK-01** | **Generowany kod nie osiąga docelowej wydajności** (brak skutecznej wektoryzacji lub fuzji) |         Ś         |        Kryt.        | ayopierre | Wczesne pomiary: benchmark naiwnego potoku zaraz po M1. Skupienie na obciążeniach wielooperacyjnych, w których fuzja daje funcylang przewagę nad C i frameworkami w trybie eager. Plan awaryjny 3.                    |
| **RSK-02** | **Złożoność środowiska uruchomieniowego / zarządzania pamięcią** (pamięci podręczne wartości leniwych, wycieki, czas życia buforów CPU/GPU) |         Ś         |          W          | ayopierre | Utrzymanie minimalnego środowiska uruchomieniowego w MVP: kilka funkcji C++ wywoływanych z generowanego LLVM IR. Własność jest jawna na granicach węzłów CFG. Uruchamianie AddressSanitizer / `compute-sanitizer` w CI.                              |
| **RSK-03** | **Reguły wyodrębniania DAG-ów nie są precyzyjnie zdefiniowane** (co stanowi granicę regionu)              |         Ś         |          W          | ayopierre | Spisanie reguł tworzenia regionów w `overview.md` / `ir-design.md` przed ich implementacją. Rozpoczęcie od zachowawczego zestawu reguł (każde `if`, wywołanie rekurencyjne lub IO kończy region) i późniejsze jego rozluźnianie.     |
| **RSK-04** | **Kryterium rekurencji ograniczonej w funkcjach przepływu danych jest nieprecyzyjne lub zbyt złożone** (analiza rekurencji) |         Ś         |          W          | ginup4    | Rekurencja jest wykrywana liniową analizą silnie spójnych składowych grafu wywołań. Jest akceptowana tylko wtedy, gdy każde wywołanie rekurencyjne zmniejsza argument będący stałą czasu kompilacji, i jest rozwijana do stałego limitu głębokości. Argumenty wyższego rzędu są sprawdzane po specjalizacji. Rozwiązanie zapasowe: odrzucanie każdej rekurencji w funkcjach przepływu danych.                  |
| **RSK-05** | **Wnioskowanie typów uwzględniające kształty lub szablony kształtów okazują się zbyt złożone**                                           |         N         |          Ś          |  ginup4   | Parametry szablonów kształtów to wyłącznie nazwy lub stałe (bez arytmetyki), więc kształty są sprawdzane przez unifikację list wymiarów, a szablony są instancjonowane osobno w każdym miejscu wywołania. Arytmetyka na wymiarach symbolicznych to przyszła praca. Plan awaryjny 2.                       |
| **RSK-06** | **Zmiany wersji LLVM/MLIR lub zepsute środowisko budowania**                                        |         N         |          W          | ayopierre | Przypięcie jednego commita LLVM (zapisanego w repozytorium). Aktualizacje świadome, a nie doraźne. Użycie MLIR ukryte za API `funcy::backend`.                                                                         |
| **RSK-07** | **Członek zespołu niedostępny lub rezygnuje** (każda osoba odpowiada za połowę kompilatora)              |         N         |        Kryt.        |   Obaj    | Przegląd kodu każdego PR przez drugiego członka zespołu. Kontrakt IR jest spisany. Każda osoba potrafi zbudować i uruchomić obie części. Decyzje projektowe trafiają do `docs/`.                                                     |
| **RSK-08** | **Rozrost zakresu funkcji języka** (monady, ADT, łańcuchy znaków) wypiera prace nad tensorami            |         Ś         |          Ś          |  ginup4   | Funkcje tensorowe mają priorytet nad IO i funkcjami ogólnymi. W MVP IO ogranicza się do wypisywania i sekwencjonowania.                                                                                          |
| **RSK-09** | **GPU niedostępne lub nie da się skonfigurować toolchainu CUDA**                                        |         N         |          N          | ayopierre | Do dyspozycji jest prywatne RTX 4050 do prac deweloperskich oraz dostęp do maszyn z RTX Blackwell / A100 / H100. Plan awaryjny 1.                                                                               |
| **RSK-10** | **Rozbieżności frontendu i backendu w kontrakcie IR**                                           |         N         |          N          |  ginup4   | Jedna wersjonowana specyfikacja (`ir-design.md`), z przykładowymi plikami JSON w `backend/examples/` używanymi jako wspólne dane testowe. Importer backendu wcześnie odrzuca nieznane lub niepoprawne dane wejściowe.                              |
| **RSK-11** | **Kumulacja pracy nad tekstem pracy dyplomowej w styczniu**                                            |         W         |          N          |   Obaj    | Pisanie wersji roboczej każdego rozdziału o architekturze zaraz po odpowiednim kamieniu milowym (M1-M3).                                                                                                                           |
| **RSK-12** | **Awaria sprzętu / utrata kodu**                                                           |         N         |          N          |   Obaj    | Częste wypychanie zmian do zdalnego repozytorium na GitHubie. Wyniki benchmarków i skrypty są wersjonowane w repozytorium.                                                                                                             |
| **RSK-13** | **Na maszynie demonstracyjnej nie da się na czas zbudować LLVM/MLIR**                                               |         N         |          N          | ayopierre | Przyniesienie na prezentację wcześniej zbudowanych plików binarnych. Opcjonalnie przygotowanie obrazu kontenera z przypiętą wersją LLVM.                                                                                                          |

*Legenda: N - niskie, Ś - średnie, W - wysokie, Kryt. - krytyczne.*

---

## 2. Plany awaryjne dla modułów wysokiego ryzyka (protokoły Planu B)

Wszystkie warunki uruchomienia Planu B są oceniane w **punkcie kontrolnym w 8-9 tygodniu**.

### Plan awaryjny 1: Backend GPU

* **Plan A (podstawowy):** Regiony DAG są obniżane przez `linalg` → `gpu` → `nvvm` i uruchamiane przez środowisko uruchomieniowe jako kernele CUDA.
* **Warunek uruchomienia Planu B:** Do 9. tygodnia żaden kompletny program nie uruchamia wygenerowanego kernela na GPU z poprawnymi wynikami.
* **Plan B (awaryjny):** Dostarczenie MVP wyłącznie dla CPU z pełną wektoryzacją. Ścieżka GPU pozostaje eksperymentalną platformą docelową (demonstracja pojedynczego kernela element po elemencie) i zostaje opisana w pracy jako przyszła praca.

### Plan awaryjny 2: Statyczne sprawdzanie kształtów

* **Plan A (podstawowy):** Typy tensorowe niosą statyczne, konkretne kształty. Niezgodności kształtów są zgłaszane przez kontroler typów.
* **Warunek uruchomienia Planu B:** Do 9. tygodnia sprawdzanie kształtów nie jest zintegrowane z wnioskowaniem HM albo sprawia, że wnioskowanie staje się niepoprawne lub nieużytecznie wolne.
* **Plan B (awaryjny):** Typ statyczny śledzi jedynie typ elementu i rząd tensora. Sprawdzanie wymiarów staje się asercjami czasu wykonania emitowanymi na granicach DAG-ów, a środowisko uruchomieniowe zgłasza ich niepowodzenie wraz z lokalizacją w kodzie źródłowym.

### Plan awaryjny 3: Wydajność

* **Plan A (podstawowy):** Własne przebiegi na poziomie DAG-ów (fuzja między operacjami, kafelkowanie, wektoryzacja uwzględniająca AVX-512) nad potokami MLIR.
* **Warunek uruchomienia Planu B:** Do 9. tygodnia własne przebiegi generują niepoprawny kod lub nie dają mierzalnego zysku względem standardowych potoków.
* **Plan B (awaryjny):** Oparcie się na standardowych potokach MLIR (fuzja element po elemencie w `linalg`, kafelkowanie, `vector` → LLVM) i rzetelne raportowanie zmierzonych wyników wraz z analizą, gdzie i dlaczego funcylang wygrywa lub przegrywa.

### Plan awaryjny 4: Transport IR

* **Plan A (podstawowy):** Frontend zapisuje JSON, a `funcy-compile` odczytuje go jako osobny proces.
* **Plan B:** Niepotrzebny. JSON jest już najprostszą opcją. Transport binarny to przyszła praca.

### Plan awaryjny 5: Niepowodzenie demonstracji na żywo podczas obrony

* **Plan A (podstawowy):** Kompilacja i uruchomienie przykładowych programów na żywo (CPU i GPU) w trakcie prezentacji.
* **Warunek uruchomienia Planu B:** Maszyna demonstracyjna nie ma GPU lub toolchainu albo coś zawiedzie na żywo.
* **Plan B (awaryjny):** Uruchomienie wcześniej zbudowanych plików binarnych lub przełączenie na wcześniej nagrany zapis ekranu z pełnym przebiegiem kompilacji i uruchomienia oraz wynikami benchmarków.
