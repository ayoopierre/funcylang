# Risk Register & Contingency Plans

**Engineering (Bachelor's) Degree Project - Faculty of MiNI, WUT**

---

## 1. Project and Technical Risk Register

|        ID        | Risk Event                                                                                     | Likelihood (L/M/H) | Impact (L/M/H/Crit) |   Owner   | Mitigation Strategy                                                                                                                                                                                          |
| :--------------: | :--------------------------------------------------------------------------------------------- | :----------------: | :-----------------: | :-------: | :----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **RSK-01** | **Generated code does not meet the performance targets** (no effective vectorisation or fusion) |         M         |        Crit        | ayopierre | Measure early: benchmark the naive pipeline right after M1. Focus on multi-operation workloads where fusion gives funcylang an advantage over C and eager frameworks. Contingency Protocol 3.                    |
| **RSK-02** | **Runtime / memory-management complexity** (lazy-value caches, leaks, CPU/GPU buffer lifetimes) |         M         |          H          | ayopierre | Keep the MVP runtime minimal: a few C++ functions called from generated LLVM IR. Ownership is explicit at CFG-node boundaries. Run AddressSanitizer / `compute-sanitizer` in CI.                              |
| **RSK-03** | **DAG extraction rules are not precisely defined** (what forms a region boundary)              |         M         |          H          | ayopierre | Write the region-formation rules down in `overview.md` / `ir-design.md` before implementing them. Start with a conservative rule set (any `if`, recursive call or IO ends a region) and relax it later.     |
| **RSK-04** | **Bounded-recursion criterion for dataflow functions is imprecise or too complex** (recursion check) |         M         |          H          | ginup4    | Recursion is found with a linear-time SCC analysis of the call graph. It is accepted only if every recursive call decreases a compile-time constant argument, and it is unrolled up to a fixed depth limit. Higher-order arguments are checked after specialisation. Fallback: reject all recursion in dataflow functions.                  |
| **RSK-05** | **Shape-aware type inference or shape templates turn out too complex**                                           |         L         |          M          |  ginup4   | Shape-template parameters are only names or constants (no arithmetic), so shapes are checked by unifying dimension lists and templates are instantiated per call site. Symbolic dimension arithmetic is future work. Contingency Protocol 2.                       |
| **RSK-06** | **LLVM/MLIR version churn or broken build environment**                                        |         L         |          H          | ayopierre | Pin a single LLVM commit (recorded in the repo). Upgrade deliberately, not ad hoc. Keep MLIR usage behind the `funcy::backend` API.                                                                         |
| **RSK-07** | **Team member unavailable or drops out** (each person owns half of the compiler)              |         L         |        Crit        |   Both    | Code review of every PR by the other member. The IR contract is written down. Each person can build and run both halves. Design decisions go in `docs/`.                                                     |
| **RSK-08** | **Scope creep in language features** (monads, ADTs, strings) displaces tensor work            |         M         |          M          |  ginup4   | Tensor features take priority over IO and general features. IO is limited to printing and sequencing in the MVP.                                                                                          |
| **RSK-09** | **GPU unavailable or CUDA toolchain cannot be set up**                                        |         L         |          L          | ayopierre | A private RTX 4050 is available for development, plus access to RTX Blackwell / A100 / H100 machines. Contingency Protocol 1.                                                                               |
| **RSK-10** | **Frontend and backend diverge on the IR contract**                                           |         L         |          L          |  ginup4   | One versioned spec (`ir-design.md`), with example JSON files in `backend/examples/` used as shared test fixtures. The backend importer rejects unknown or invalid input early.                              |
| **RSK-11** | **Thesis-writing workload accumulates in January**                                            |         H         |          L          |   Both    | Draft each architecture chapter right after the corresponding milestone (M1-M3).                                                                                                                           |
| **RSK-12** | **Hardware failure / loss of code**                                                           |         L         |          L          |   Both    | Push to the GitHub remote frequently. Benchmark results and scripts are versioned in the repo.                                                                                                             |
| **RSK-13** | **Demo machine cannot build LLVM/MLIR in time**                                               |         L         |          L          | ayopierre | Bring pre-built binaries to the demo. Optionally provide a container image with the pinned LLVM.                                                                                                          |

---

## 2. Contingency Plans for High-Risk Modules (Plan B Protocols)

All Plan B triggers are evaluated at the **week 8-9 checkpoint**.

### Contingency Protocol 1: GPU Backend

* **Plan A (Primary):** DAG regions are lowered through `linalg` → `gpu` → `nvvm` and dispatched as CUDA kernels by the runtime.
* **Plan B Trigger:** By week 9, no end-to-end program runs a generated kernel on the GPU with correct results.
* **Plan B (Contingency):** Ship a CPU-only MVP with full vectorisation. The GPU path is kept as an experimental target (single element-wise kernel demo) and described as future work in the thesis.

### Contingency Protocol 2: Static Shape Checking

* **Plan A (Primary):** Tensor types carry static, concrete shapes. Shape mismatches are reported by the type checker.
* **Plan B Trigger:** By week 9, shape checking is not integrated with HM inference, or it makes inference unsound or unusably slow.
* **Plan B (Contingency):** The static type tracks only the element type and rank. Dimension checks become runtime assertions emitted at DAG boundaries, and the runtime reports their failure with a source location.

### Contingency Protocol 3: Performance

* **Plan A (Primary):** Custom DAG-level passes (cross-operation fusion, tiling, AVX-512-aware vectorisation) on top of the MLIR pipelines.
* **Plan B Trigger:** By week 9, the custom passes produce incorrect code or no measurable gain over stock pipelines.
* **Plan B (Contingency):** Rely on stock MLIR pipelines (`linalg` elementwise fusion, tiling, `vector` → LLVM) and report the measured results honestly, analysing where and why funcylang wins or loses.

### Contingency Protocol 4: IR Transport

* **Plan A (Primary):** The frontend writes JSON, and `funcy-compile` reads it as a separate process.
* **Plan B:** None needed. JSON is already the simplest option. A binary transport is future work.

### Contingency Protocol 5: Live Demo Failure during Defense

* **Plan A (Primary):** Compile and run example programs live (CPU and GPU) during the presentation.
* **Plan B Trigger:** The demo machine lacks a GPU or the toolchain, or something goes wrong live.
* **Plan B (Contingency):** Run pre-built binaries, or switch to a pre-recorded screencast of the full compile-and-run flow and the benchmark results.
