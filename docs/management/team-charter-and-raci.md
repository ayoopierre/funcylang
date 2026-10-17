# Team Charter and Responsibility Assignment Matrix (RACI)

**Engineering (Bachelor's) Degree Project - Faculty of MiNI, WUT**

---

## 1. General Project Information

* **Project Title:** *Funcylang: Design and implementation of functional language for tensor operations with multi-level IR and modular code generation for CPU and GPU architectures*
* **Project Team:**
  * **ayopierre** (Backend / Runtime / Performance)
    MLIR backend, DAG extraction, CPU and GPU code generation, runtime, CI, benchmarks of the generated code.
  * **ginup4** (Frontend / Type System / Toolchain)
    Language specification, grammar, type checker, frontend→backend IR contract, CLI driver and build.
* **Supervisor:** TBD
* **Main Repository:** Private GitHub repository. It will be made public once the project matures.

---

## 2. Communication Rules and Tools

* **Primary Communication Channels:** Messenger (day-to-day) and Discord (longer technical discussions, calls).
* **Issue Tracker:** GitHub Issues in the project repository.
* **Recurring Team Sync:** At least weekly. In practice, the team syncs every 2-3 days.
* **Supervisor Consultations:** Frequency and format not yet agreed with the supervisor (TBD).

---

## 3. Responsibility Assignment Matrix (RACI Matrix)

Role definitions:

* **R (Responsible):** The person completing the task (direct author of code / documentation).
* **A (Accountable):** The individual ultimately answerable for delivery quality and deadlines (**exactly 1 person per deliverable!**).
* **C (Consulted):** The subject matter expert consulted for technical input and review.
* **I (Informed):** The person kept up to date on progress and final decisions.

| Task / Deliverable                                                     |   ayopierre    |     ginup4     |
| :--------------------------------------------------------------------- | :------------: | :------------: |
| **Scope, schedule and project documentation**                    | **A / R** |       R        |
| **Language specification & grammar (parser)**                    |       C        | **A / R** |
| **Type checker (incl. static tensor shapes)**                    |       C        | **A / R** |
| **Frontend→backend IR contract (`ir-design.md`)**                 |       C        | **A / R** |
| **Recursion analysis for mapped functions**                      |       C        | **A / R** |
| **DAG extraction / CFG region formation**                        | **A / R** |       R        |
| **MLIR lowering - CPU (vectorised)**                             | **A / R** |       I        |
| **MLIR lowering - GPU (CUDA / NVVM)**                            | **A / R** |       I        |
| **Runtime (CFG execution, memory / lazy caches, IO, transfers)** | **A / R** |       C        |
| **CLI driver & build system**                                    |       C        | **A / R** |
| **CI & test infrastructure**                                     | **A / R** |       C        |
| **Benchmarks & evaluation - generated code**                     | **A / R** |       I        |
| **Benchmarks & evaluation - frontend / compile-time performance** |       I        | **A / R** |
| **Thesis: Introduction and background**                          | **A / R** |       R        |
| **Thesis: Frontend architecture chapter**                        |       C        | **A / R** |
| **Thesis: Backend architecture chapter**                         | **A / R** |       C        |
| **Thesis: Evaluation / benchmarks chapter**                      | **A / R** |       R        |

> The handoff of DAG extraction and recursion analysis is shared: the frontend provides the information (call graph, purity, types), and the backend forms the regions. For accountability, the backend owner is **A**.
