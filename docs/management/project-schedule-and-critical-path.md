# Project Schedule and Critical Path Analysis

**Winter Semester 2026/27 - Funcylang Project Team**

---

## 1. Calendar Assumptions and Defensive Schedule Strategy

* Semester duration: 15 teaching weeks. Week 1 is assumed to start on **1 October 2026** (to be confirmed), so the date of this document (17 October 2026) falls in **week 3**.
* Final deadline for uploading the thesis to the APD system: **February 1, 2027**.
* The plan is **milestone-driven**: each stage ends with a program that runs end to end. Optimisation work starts only after an unoptimised but correct CPU and GPU pipeline exists.
* Fallback (Plan B) decisions for high-risk modules are taken at the **week 8-9 checkpoint** (see [`risk-register-and-contingency.md`](risk-register-and-contingency.md)).
* Thesis chapters are drafted alongside implementation, not only in January.

---

## 2. Weekly Schedule (15 Weeks)

```
[Week 01-03] Stage 0: Parser, basic typed IR, high-level design, requirements      (parser + basic IR DONE)
[Week 03-05] Stage 1: Handoff IR spec, backend IR ingestion, tensor types, recursion check
[Week 06-07] Stage 2: First DAG extraction, naive CPU codegen, minimal runtime  -> M1: first E2E CPU program
[Week 08-09] Stage 3: GPU (CUDA/NVVM) codegen, host<->device runtime            -> M2: first E2E GPU program
             CHECKPOINT: Plan B decisions (GPU, shapes, performance)
[Week 10-11] Stage 4: Monadic IO, printing, imports, CLI; fusion/vectorisation  -> M3: feature-complete MVP
[Week 12-13] Stage 5: Optimisation passes, benchmark suite and baselines
[Week 14-15] Stage 6: Benchmark results, thesis chapters (frontend, backend, evaluation)
[January]    Thesis finalisation, supervisor review, APD upload (by Feb 1)
```

|        Week        | Milestone / Stage                    | Scope of Work                                                                                                                   | Accountable (RACI: A) |    Risk Buffer    |
| :----------------: | :----------------------------------- | :------------------------------------------------------------------------------------------------------------------------------ | :-------------------: | :---------------: |
| **W01-W03** | Kickoff & Concept                    | LALRPOP parser, basic typed IR, HM constraint solver (in progress), `docs/README.md`, requirements, RACI, risk register        |       ginup4        |       None       |
| **W03-W04** | **Handoff IR contract**        | Write `ir-design.md`, emit it as JSON from the frontend, extend `funcy-compile`'s importer to the full node set                  |       ginup4        |      3 days      |
| **W04-W05** | Types & analysis                     | Static-shape tensor types in the type checker, shape errors with locations, call-graph SCC recursion check for mapped functions |       ginup4        |      3 days      |
| **W06-W07** | **M1: First E2E CPU program** | DAG extraction v1 (CFG of DAG regions), lowering of basic intrinsics to `linalg` → LLVM (no tuning), minimal C++ runtime, linking |      ayopierre      |      4 days      |
| **W08-W09** | **M2: First E2E GPU program** | `gpu` → `nvvm` lowering, cubin embedding, runtime kernel launch and host↔device buffers, target selection in CLI              |      ayopierre      |      3 days      |
| **W09**     | **Plan B checkpoint**          | Go / no-go for the GPU backend, static shapes and the custom optimisation passes                                                  |      ayopierre      |       None       |
| **W10-W11** | **M3: Feature-complete MVP**   | Monadic IO and printing for all primitive types and tensors, imports, strings; `funcyc` CLI; first fusion/vectorisation passes     |       ginup4        |      4 days      |
| **W12-W13** | Optimisation & benchmarks            | Fusion and tiling of DAGs, AVX-512 vectorisation, GPU kernel tuning; benchmark harness and C / NumPy / PyTorch baselines          |      ayopierre      |      5 days      |
| **W14-W15** | Evaluation & thesis                  | Final measurements (CPU scalar vs AVX-512, RTX 4050 GPU), charts, frontend and backend chapters, evaluation chapter            |      ayopierre      |   Winter break   |
| **January** | APD Submission                       | Introduction, editing, supervisor review, demo screencast, APD upload                                                             |      ayopierre      |    Until Feb 1    |

---

## 3. Critical Path Identification

The critical path runs through the frontend→backend IR contract: all backend work beyond the current scalar prototype waits for it. GPU code generation sits on the critical path because GPU support is part of the MVP. The Plan B checkpoint in week 9 exists so that the GPU work cannot block the CPU-only evaluation.

```mermaid
flowchart LR
    A["Parser + basic typed IR (W01-W03, done)"] --> B["Handoff IR spec + JSON emission (W03-W04)"]
    B --> C["Backend IR ingestion (W04-W05)"]
    C --> D["DAG extraction v1 / CFG regions (W06)"]
    D --> E["Naive CPU codegen + minimal runtime (W06-W07) - M1"]
    E --> F["GPU / NVVM codegen + runtime launch (W08-W09) - M2"]
    F --> G["Optimisation passes: fusion, vectorisation (W10-W13)"]
    G --> H["Benchmarks and evaluation (W12-W14)"]
    H --> I["Thesis evaluation chapter (W14-W15)"]
    I --> J["APD submission (by Feb 1)"]

    subgraph Parallel ["Non-Critical Path (Parallel)"]
        K["Static-shape tensor types + shape diagnostics (W04-W06)"]
        L["Recursion SCC check (W05-W06)"]
        M["Monadic IO, printing, imports, CLI (W08-W11)"]
        N["CI and test infrastructure (W04-W08)"]
        O["Thesis: introduction, frontend and backend chapters (W08-W15)"]
    end
```

> [!WARNING]  **Critical Path Note:**
> Any delay in the handoff IR specification (`ir-design.md`) delays the backend directly, and through it every benchmark. The IR contract should therefore be frozen in a minimal form first (scalars, tensors, basic intrinsics, function application, conditionals) and extended in a backwards-compatible way afterwards. The type checker's tensor support can run in parallel as long as the IR already carries tensor types.
