# Karta zespołu i macierz przypisania odpowiedzialności (RACI)

**Projekt dyplomowy inżynierski - Wydział Matematyki i Nauk Informacyjnych (MiNI), PW**

---

## 1. Ogólne informacje o projekcie

* **Tytuł projektu:** *Funcylang: Projekt i implementacja języka funkcyjnego do operacji na tensorach z wielopoziomową reprezentacją pośrednią (IR) i modułowym generowaniem kodu dla architektur CPU i GPU*
* **Zespół projektowy:**
  * **ayopierre** (Backend / Środowisko uruchomieniowe / Wydajność)
    Backend MLIR, wyodrębnianie DAG-ów, generowanie kodu dla CPU i GPU, środowisko uruchomieniowe, CI, benchmarki generowanego kodu.
  * **ginup4** (Frontend / System typów / Narzędzia)
    Specyfikacja języka, gramatyka, kontroler typów, kontrakt IR frontend→backend, sterownik CLI i system budowania.
* **Promotor:** mgr inż. Paweł Sobótka
* **Główne repozytorium:** Prywatne repozytorium na GitHubie. Zostanie upublicznione, gdy projekt osiągnie odpowiednią dojrzałość.

---

## 2. Zasady i narzędzia komunikacji

* **Główne kanały komunikacji:** Messenger (komunikacja bieżąca) i Discord (dłuższe dyskusje techniczne, rozmowy głosowe).
* **System zgłoszeń:** GitHub Issues w repozytorium projektu.
* **Regularne spotkania zespołu:** Co najmniej raz w tygodniu. W praktyce zespół synchronizuje się co 2-3 dni.
* **Konsultacje z promotorem:** Częstotliwość i forma nie zostały jeszcze uzgodnione z promotorem (do ustalenia).

---

## 3. Macierz przypisania odpowiedzialności (macierz RACI)

Definicje ról:

* **R (Responsible - Wykonujący):** Osoba realizująca zadanie (bezpośredni autor kodu / dokumentacji).
* **A (Accountable - Odpowiedzialny):** Osoba ostatecznie odpowiadająca za jakość i terminowość dostarczenia (**dokładnie 1 osoba na każdy produkt!**).
* **C (Consulted - Konsultowany):** Ekspert merytoryczny konsultowany w sprawach technicznych i przy przeglądach.
* **I (Informed - Informowany):** Osoba na bieżąco informowana o postępach i ostatecznych decyzjach.

| Zadanie / Produkt                                                      |   ayopierre    |     ginup4     |
| :--------------------------------------------------------------------- | :------------: | :------------: |
| **Zakres, harmonogram i dokumentacja projektu**                    | **A / R** |       R        |
| **Specyfikacja języka i gramatyka (parser)**                    |       C        | **A / R** |
| **Kontroler typów (w tym statyczne kształty tensorów)**                    |       C        | **A / R** |
| **Kontrakt IR frontend→backend (`ir-design.md`)**                 |       C        | **A / R** |
| **Analiza rekurencji dla funkcji przepływu danych**                      |       C        | **A / R** |
| **Wyodrębnianie DAG-ów / tworzenie regionów CFG**                        | **A / R** |       R        |
| **Obniżanie MLIR - CPU (zwektoryzowane)**                             | **A / R** |       I        |
| **Obniżanie MLIR - GPU (CUDA / NVVM)**                            | **A / R** |       I        |
| **Środowisko uruchomieniowe (wykonanie CFG, pamięć / pamięci podręczne wartości leniwych, IO, transfery)** | **A / R** |       C        |
| **Sterownik CLI i system budowania**                                    |       C        | **A / R** |
| **CI i infrastruktura testowa**                                     | **A / R** |       C        |
| **Benchmarki i ewaluacja - generowany kod**                     | **A / R** |       I        |
| **Benchmarki i ewaluacja - wydajność frontendu / czasu kompilacji** |       I        | **A / R** |
| **Praca dyplomowa: Wstęp i podstawy teoretyczne**                          | **A / R** |       R        |
| **Praca dyplomowa: Rozdział o architekturze frontendu**                        |       C        | **A / R** |
| **Praca dyplomowa: Rozdział o architekturze backendu**                         | **A / R** |       C        |
| **Praca dyplomowa: Rozdział o ewaluacji / benchmarkach**                      | **A / R** |       R        |

> Styk wyodrębniania DAG-ów i analizy rekurencji jest współdzielony: frontend dostarcza informacje (graf wywołań, czystość, typy), a backend tworzy regiony. Ze względu na rozliczalność rolę **A** pełni właściciel backendu.
