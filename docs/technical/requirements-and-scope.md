# Stage 1 Document: Requirements Specification and Project Scope

**Engineering (Bachelor's) Degree Project - Faculty of MiNI, WUT**

---

## 1. Document Metadata and Change History

|    Version    |    Date    |        Author         | Description of Change                                        |
| :-----------: | :--------: | :-------------------: | :----------------------------------------------------------- |
| **1.0** | 17.10.2026 | ayopierre, ginup4 | Baseline version, based on the agreed high-level design (`docs/README.md`) |

* **Project Title:** *Funcylang: Design and implementation of functional language for tensor operations with multi-level IR and modular code generation for CPU and GPU architectures*
* **Authors:** ayopierre - Mikołaj Matałowski (backend, runtime, evaluation), ginup4 - Wiktor Pańczak (frontend, type system, toolchain). 
* **Supervisor:** mgr. inż. Paweł Sobótka
* **Detailed technical design:** [`overview.md`](overview.md) (WIP not shared on repo yet)

---

## 2. One-Sentence Engineering / Research Problem Formulation

> *"The objective of this project is to design and implement a statically typed, Haskell-like functional language with built-in, statically shaped tensors, whose compiler groups pure tensor expressions into dataflow graphs and lowers them through MLIR to vectorised CPU code and CUDA GPU kernels, so that multi-operation tensor programs written in funcylang run faster than equivalent hand-written C code compiled at `-O3` for CPU"*

---

## 3. Project Scope: MVP vs. Future Work (Scope Management)

### 3.1. Minimum Viable Product (MVP - Passing Scope)

1. **Frontend (Rust).** A parser for the Haskell-like syntax (functions, lambdas, `let`, `if`, pattern matching, algebraic data types, `newtype`, type aliases, user-defined infix operators). A Hindley-Milner type checker extended with built-in tensor types with **static (concrete) shapes**, which reports shape mismatches at compile time.
2. **Primitive types.** The element types `f32`, `f64`, `i32`, `bool`, plus `char` and plain strings. Tensors of arbitrary rank over the numeric/boolean element types.
3. **Effects and IO.** Monadic IO, where side-effecting code is explicitly sequenced and separated from pure code. A built-in display/print operation for every primitive type and for tensors of primitive types.
4. **Multi-file programs.** A simple import mechanism that works like C headers (the imported file's declarations become visible). No module system.
5. **Recursion analysis.** A terminating static check that rejects, with an error, any function applied element-wise to a tensor (`map` and the indexed map) that is directly or mutually recursive.
6. **Frontend → backend IR.** A defined, versioned JSON IR (specified in [`ir-design.md`](ir-design.md)) that carries typed, pure expressions and the program's control structure to the backend.
7. **Dataflow extraction (backend).** Partitioning the program into a **control-flow graph whose nodes contain DAGs** of pure tensor computation. The DAGs are made as large as possible. Conditionals on runtime values, recursion and IO form the region boundaries.
8. **MLIR code generation** for the basic tensor-operation set (see [`overview.md` §5](overview.md#5-tensor-intrinsics) - WIP not avaible in the repo yet):
   * **CPU:** `linalg` → `vector` → LLVM, using AVX-512 where the host supports it.
   * **GPU:** a single architecture: NVIDIA via the MLIR `gpu` → `nvvm` path (PTX/cubin).
9. **Runtime.** Control flow, CFG traversal and the host code are generated as ordinary LLVM IR (not interpreted). They are linked against a minimal C++ runtime library that provides memory management (allocation, release, lazy-value caches), host↔device transfers, kernel launch and IO primitives.
10. **CLI.** A single command (a shell script is acceptable) that runs all compilation steps and produces a native executable: `funcyc program.fl --target=cpu|gpu -o program`.
11. **Evaluation.** Benchmarks comparing funcylang against hand-written C (scalar and AVX-512), and against NumPy and PyTorch, on matmul and multi-operation tensor workloads. CPU and consumer GPU (RTX 4050) results.

### 3.2. Out of Scope (Future Work)

1. **Speculative execution** of control-flow-graph blocks, based on runtime statistics and free hardware capacity.
2. **C/C++ interoperability**: foreign calls treated as effectful operations, in the same way as IO.
3. **Language Server Protocol (LSP)** support for editors.
4. **More hardware targets**: AMD GPUs (ROCm/ROCDL), and **HDL generation**, where CFG nodes become hardware blocks that communicate through FIFOs.
5. **Forward-mode automatic differentiation** through dual numbers for tensor intrinsics.
6. **Shape inference / symbolic (dynamic) dimensions** in tensor types.
7. **Tensors of user-defined element types**, with programmer-supplied display functions.
8. **Recursive maps executed on the CPU**: replacing the MVP compile error with a warning plus a vectorised CPU fallback.

---

## 4. Functional Requirements (User Stories & Acceptance Criteria)

> **Note:** The tensor surface syntax is not frozen yet. The code snippets below are illustrative. The final syntax will be fixed in the language reference.

### **US-01: Compiling and Running a Tensor Program on the CPU**

* **As a:** Scientific / ML programmer,
* **I want to:** Write a matrix multiplication followed by element-wise operations in funcylang and compile it with
  a single command,
* **So that:** I get a fast, vectorised native executable without writing low-level code.

```haskell
layer :: Tensor f32 [512, 256] -> Tensor f32 [256, 128] -> Tensor f32 [512, 128];
layer x w = map relu (x `matmul` w);
```

> **Acceptance Criteria (Gherkin):**
>
> * **Given:** A well-typed program `layer.fl` whose `main` prints the result of `layer` on constant inputs,
> * **When:** The user runs `funcyc layer.fl --target=cpu -o layer && ./layer`,
> * **Then:** The compiler exits with code `0`, and the executable prints a tensor whose values match a NumPy
>   reference within the tolerance of NFR-05.

---

### **US-02: Compile-Time Detection of a Tensor Shape Mismatch**

* **As a:** Scientific / ML programmer,
* **I want to:** Get a precise compile-time error when I combine tensors of incompatible shapes,
* **So that:** Shape bugs never reach runtime.

> **Acceptance Criteria (Gherkin):**
>
> * **Given:** A program that applies `matmul` to `Tensor f32 [512, 256]` and `Tensor f32 [128, 128]`,
> * **When:** The user compiles it,
> * **Then:** No executable is produced, the compiler exits with a non-zero code, and the error message contains the
>   file name, line and column of the offending expression, the operation name, and both operand shapes (and,
>   where possible, the expected shape).

---

### **US-03: Rejecting a Recursive Function Mapped over a Tensor**

* **As a:** Scientific / ML programmer,
* **I want to:** Be told at compile time when a function I `map` over a tensor is recursive,
* **So that:** I know my code cannot be parallelised and why.

> **Acceptance Criteria (Gherkin):**
>
> * **Given:** A program `map fact t`, where `fact n = if n == 0 then 1 else n * fact (n - 1)`,
> * **When:** The user compiles it,
> * **Then:** The compiler reports an error that names `fact`, shows the recursive call chain (for mutual recursion,
>   the whole cycle), and points to the `map` application site.
> * **Scenario (Non-recursive helper):**
> * **When:** The mapped function only calls other non-recursive functions,
> * **Then:** Compilation succeeds and the map is lowered to a parallel kernel.

---

### **US-04: Selecting the GPU Target**

* **As a:** Scientific / ML programmer with an NVIDIA GPU,
* **I want to:** Compile the same unchanged program for the GPU,
* **So that:** The large tensor computations run on the accelerator.

> **Acceptance Criteria (Gherkin):**
>
> * **Given:** The program from US-01 and a machine with a CUDA-capable GPU and driver,
> * **When:** The user runs `funcyc layer.fl --target=gpu -o layer_gpu && ./layer_gpu`,
> * **Then:** The tensor DAGs execute as CUDA kernels (visible in `nsys` / `nvidia-smi`), the control flow runs on the
>   CPU, and the printed output matches the CPU build within the tolerance of NFR-05.
> * **Scenario (No GPU present):**
> * **When:** The GPU binary is started on a machine without a usable CUDA device,
> * **Then:** It exits with a clear runtime error message (not a crash).

---

### **US-05: Printing Values with Monadic IO**

* **As a:** Programmer,
* **I want to:** Print scalars, strings and tensors from `main` in a sequenced, monadic way,
* **So that:** I can inspect results while the rest of the program stays pure.

> **Acceptance Criteria (Gherkin):**
>
> * **Given:** A `main` that prints an `i32`, an `f64`, a `bool`, a string and a `Tensor f32 [2, 3]`, in that order,
> * **When:** The program is compiled and run,
> * **Then:** All five values appear on standard output in program order, and the tensor is printed in a readable
>   nested-bracket format.

---

### **US-06: Splitting a Program Across Files**

* **As a:** Programmer,
* **I want to:** Import declarations from another `.fl` file,
* **So that:** I can reuse helper functions across programs.

> **Acceptance Criteria (Gherkin):**
>
> * **Given:** `main.fl` imports `linalg.fl`, which defines `relu`,
> * **When:** `main.fl` is compiled,
> * **Then:** `relu` is visible in `main.fl`. A missing file or a duplicate definition is reported as an error with
>   its location.

---

## 5. Quantifiable Non-Functional Requirements (NFRs)

> Thresholds marked *(proposed)* are initial targets set by the authors. They will be confirmed after the first
> end-to-end benchmarks.

|        ID        | Category                              | Target Quantifiable Metric                                                                                                                                                                                              | Verification Method                         |
| :--------------: | :------------------------------------ | :---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | :------------------------------------------ |
| **NFR-01** | **CPU performance vs. C**       | On multi-operation tensor workloads (≥ 3 chained tensor operations, ≥ 2²⁰ elements), the funcylang CPU binary is **faster than** an equivalent hand-written C implementation compiled with `clang -O3 -march=native`. | Benchmark suite, median of ≥ 10 runs          |
| **NFR-02** | **CPU performance vs. frameworks** | On the same workloads, the median runtime is within **2×** of NumPy and PyTorch (CPU, eager) *(proposed)*. Single `matmul` 1024×1024 f32 is reported but is not a pass/fail criterion.                                   | Benchmark suite                              |
| **NFR-03** | **Vectorisation benefit**       | The AVX-512 build is at least **2×** faster than the scalar (non-vectorised) build of the same program on element-wise workloads *(proposed)*.                                                                         | Benchmark suite, two CPU pipeline configs    |
| **NFR-04** | **GPU performance**             | On an RTX 4050, for workloads ≥ 2²⁴ elements, the GPU build including host↔device transfer is faster than the funcylang AVX-512 CPU build *(proposed)*.                                                               | Benchmark suite, `nsys` timings               |
| **NFR-05** | **Numerical correctness**       | The maximum relative error against a float64 NumPy reference is ≤ 1e-4 for `f32` and ≤ 1e-10 for `f64` results *(proposed)*. Integer and boolean results are bit-exact.                                                     | Differential tests against NumPy             |
| **NFR-06** | **Compiler termination**        | Type checking, recursion analysis and DAG extraction are guaranteed to terminate (the recursion check is a linear-time call-graph SCC analysis). No program in the test suite runs into the CI compile timeout of 60 s.   | Algorithm design review, CI timeout          |
| **NFR-07** | **Diagnostics quality**         | 100% of syntax, type, shape and recursion errors in the negative test suite report `file:line:column` and a short excerpt of the offending source. Shape errors additionally print both shapes.                           | Golden-output negative tests                 |
| **NFR-08** | **Build reproducibility**       | The exact LLVM/MLIR commit, Rust toolchain and CUDA version are recorded in the repository. A clean build following `README.md` succeeds on Ubuntu without manual steps beyond installing those dependencies.            | Clean-machine / CI build                      |

---

## 6. Glossary

| Term                                 | Definition                                                                                                                                                                                                 |
| :----------------------------------- | :--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **APD (Archiwum Prac Dyplomowych)**  | The WUT thesis archive: the official portal for thesis submission, anti-plagiarism verification and archiving.                                                                                         |
| **Bounded recursion**                | Recursion whose depth is known at compile time and can therefore be unrolled. In the MVP, any recursion in a mapped function is rejected; bounded recursion is treated as future work.                  |
| **CFG (Control-Flow Graph)**         | A graph whose nodes are regions of computation and whose edges are possible transfers of control. In funcylang, every CFG node holds a DAG, and control moves between nodes based on the DAG results.           |
| **DAG (Directed Acyclic Graph)**     | The representation of a pure computation without control flow. Nodes are operations, edges are data dependencies.                                                                                          |
| **DAGable expression**               | An expression that can be represented as a DAG: pure, free of data-dependent control flow and free of unbounded recursion. Lambda bodies passed to `map` or `emap` must be DAGable.                                    |
| **Dataflow graph**                   | A computation model in which operations run as soon as their inputs are available. Here it is used as a synonym for the DAG inside a CFG node.                                                          |
| **MLIR**                             | Multi-Level Intermediate Representation: an LLVM sub-project and compiler infrastructure for building IRs at many abstraction levels, connected by lowering passes.                                         |
| **Dialect (MLIR)**                   | A named set of MLIR operations and types at a given abstraction level, e.g. `linalg`, `vector`, `gpu`, `llvm`.                                                                                                |
| **EnumerableAdd / indexed map**      | A parallel loop over the elements of a tensor that passes **both the index and the value** of each element to a DAGable function. The function's results form a new tensor.                                      |
| **Hindley-Milner (HM)**              | A type system and inference algorithm for polymorphic functional languages. Funcylang extends it with tensor types carrying static shapes.                                                                    |
| **Lowering**                         | Translating IR from a higher abstraction level to a lower one, e.g. `linalg` → loops → LLVM IR.                                                                                                            |
| **`linalg`**                         | The MLIR dialect for structured linear-algebra operations (`matmul`, `generic`, element-wise ops) that supports tiling, fusion and vectorisation.                                                           |
| **MVP (Minimum Viable Product)**     | The minimal functional scope that meets all foundational requirements for project evaluation and defense.                                                                                             |
| **NVVM / PTX**                       | NVIDIA's LLVM-based IR and its virtual GPU assembly language. They are the targets of the MLIR `gpu` → `nvvm` lowering.                                                                                       |
| **Static shape**                     | A tensor shape whose rank and every dimension are compile-time constants written in (or inferred into) the type, e.g. `Tensor f32 [512, 256]`.                                                           |
| **Tensor shape**                     | The list of dimension sizes of a tensor. Its length is the rank.                                                                                                                                          |
| **Tree IR / handoff IR**             | The typed, JSON-serialised IR emitted by the Rust frontend and consumed by the C++/MLIR backend. Specified in `ir-design.md`.                                                                              |
| **Vectorisation**                    | Executing one instruction on several data elements at once with SIMD registers (here: AVX-512 on x86-64).                                                                                                  |

---

## 7. Preliminary Risk Register and Role Allocation

*(Detailed Risk Register and RACI Matrix are defined in dedicated documents: [`management/risk-register-and-contingency.md`](../management/risk-register-and-contingency.md) and [`management/team-charter-and-raci.md`](../management/team-charter-and-raci.md).)*

---

## 8. Formal Supervisor Acceptance

* [ ] **Scope and MVP Sign-off:** The supervisor has approved the project scope.

**Supervisor Signature:** ............................................................ **Date:** ....................
