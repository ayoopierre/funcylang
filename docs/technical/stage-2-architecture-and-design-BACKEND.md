# Document Stage 2: System Architecture and Technical Design (Architecture & Technical Design)

---

## 1. System Architecture and Design

### 1.1 Backend: modules and their responsibilities

The compiler backend takes the handoff IR (HIR) emitted by the frontend and produces a native executable for the selected target (CPU or NVIDIA GPU). The backend works *out of context*: everything that needs global knowledge of the program (types, purity, recursion, usage) is computed by the frontend and encoded in the HIR. The backend does not interpret the program. All code, including control flow and host code, is compiled to LLVM IR; hand-written code is limited to a small runtime library called from the generated code.

The HIR is a small, lazy, higher-order, lambda-lifted core language (close to GHC's STG): global functions with knownarity and no free variables, CAFs (lazy global constants), `let`, `if`, `match`, constructors (`pack`), applications
of functions / built-ins, and an explicit world token that orders IO effects.

The backend consists of the following stages:

```mermaid
flowchart TD
    JSON["HIR (JSON)"] --> PARSE["HIR parsing + verification"]
    PARSE --> IMPORT["Import: HIR AST to funcy + arith + scf + func"]
    IMPORT --> FOPT["Functional optimisations (MLIR passes)"]
    FOPT --> REG["Region formation: CFG of pure DAG kernels"]
    REG --> STD["funcy to std (func/arith/scf + tensor/linalg)"]
    STD --> TOPT["Tensor optimisations: fusion, tiling, bufferization"]
    TOPT --> CPU["CPU path: vector to LLVM (AVX-512)"]
    TOPT --> GPU["GPU path: gpu to NVVM to cubin"]
    STD --> RT["funcy to runtime: thunks, closures, ADTs to llvm + libfuncyrt calls"]
    CPU --> LINK["LLVM IR to object file, link with libfuncyrt (+ CUDA runtime)"]
    GPU --> LINK
    RT --> LINK
    LINK --> BIN["Native executable"]
```

#### HIR parsing and verification

The JSON document is parsed into an in-memory AST (`funcy::hir::Program`). The verifier then checks the structural correctness of the program: unique and bound local ids, known function/CAF/built-in names, built-in and constructor arity, and (once the frontend emits them) type and shape consistency of every built-in application. Invalid input is rejected with a diagnostic pointing to the JSON location (e.g. `funcs[3].body.args[1]`) before any MLIR is built.

#### Import (HIR to MLIR)

A single-pass, structural translation of the AST into MLIR. The importer makes no optimisation decisions; it faithfully represents the semantics of the program in the `funcy` dialect together with upstream dialects (`arith` for built-ins and literals, `scf` for `if`, `func` for functions). Laziness, partial application, ADTs and the world token are preserved in the IR (types, op traits and attributes), so later passes do not have to rediscover them. As a bootstrap (milestone B1), the same importer can run in a *strict-subset* mode that emits plain `func`/`arith`/`scf` directly for programs that use only saturated calls and built-ins.

#### Functional optimisations

All functional reasoning is implemented as MLIR passes over the `funcy` dialect, run iteratively (simplifier loop):

- **Arity resolution:** folding `apply(pap f a, b)` into a known saturated call, splitting over-saturated calls.
- **Strictification and worker/wrapper:** using the frontend's usage annotations (`0 ? 1 S L`) or a backend demand analysis to evaluate values eagerly, remove `thunk`/`force` pairs, and change `lazy<T>` to `T`.
- **Inlining and canonicalisation:** upstream MLIR inliner, CSE (common sub-expression), DCE (dead code elimination) and canonicalisation, enabled by correct purity and speculation traits on `funcy` ops; case-of-known-constructor folding.
- **Higher-order specialisation (template approach):** cloning functions such as `map f` per concrete `f` and inlining it, followed by a recursion check (call graph strongly connected components) for functions used inside tensor maps.
- **Let-floating and tail recursion:** moving lazy bindings into the branches that need them; turning self tail calls into loops (`scf.while`).

#### Region formation

The program is turned into a host-level control-flow graph whose nodes are **DAGs of pure, strict, non-recursive computation**. Each DAG is outlined into a separate kernel function (or not neceserily - for large DAG components we might look for heuristics for split, large issue is that allocation has to synchronize between subsequent DAG kernel calls - even when using runtime level allocator from preallocated CUDA driver pool). Region boundaries are placed at `if`s with a runtime condition, calls to recursive functions, and IO operations (world-token chain). This pass runs late, after specialisation and inlining, so the DAGs are as large as possible.

*Note (not MVP)* - at this point we may add annotations (stored later in `funcy::tensor<>` ABI) used for speculative execution. This can be implemented by seperate, runtime managed thread that observes core code execution pipeline and try predict which tensors may be required in the future. If such detection is done we may check for hw-usage and execute. In such case DAG kernel with dependency to that tensor, on execution may discover that materialization of such tensor is already in on-goin and should be awaited. This points to highly asynchronous pipeline - which might be natural evolution of backend approach to the exectuion.

#### Lowering and code generation

- **funcy to std:** strict, typed code is converted to `func`/`arith`/`scf`; tensor built-ins are lowered to `linalg` named ops or `linalg.generic` on `tensor` values (value semantics).
- **Tensor optimisations:** element-wise fusion of `linalg` producers/consumers, tiling, and One-Shot Bufferization (using linearity information from `1` usage annotations for in-place updates).
- **CPU path:** `linalg` to `vector` to `scf`/`cf` to LLVM dialect to LLVM IR, with the vector width taken from the target CPU (AVX-512). A scalar build (vectorisation disabled) is kept for comparison.
- **GPU path:** `linalg` to parallel loops to `gpu` dialect (kernel outlining) to NVVM to cubin/PTX embedded in the host binary; host-side kernel launches and host-device transfers.
- **funcy to runtime:** the remaining lazy / higher-order constructs (thunks, partial applications, constructors, CAFs, unknown calls) are lowered to LLVM dialect and calls to `libfuncyrt`.
- **Emission:** LLVM IR is translated to an object file and linked with `libfuncyrt` (and the CUDA runtime for the GPU target).

#### Runtime library (`libfuncyrt`)

A small C/C++ library with a C ABI that the generated code calls. It provides program entry and lifecycle, heap objects (thunks, closures, ADT values), tensor buffer allocation and reference counting, host-device transfers and kernel launch (reusing MLIR's CUDA runtime wrappers), IO (printing primitives, strings and tensors) and runtime error reporting.

### 1.2 Modules design: interfaces, dependencies, layers

The backend is written in C++ on top of MLIR/LLVM and follows the layout of out-of-tree MLIR projects:

| Module          | Location                         | Responsibility                                                       |
| :-------------- | :------------------------------- | :------------------------------------------------------------------- |
| `hir`           | `include/funcy/hir`, `lib/hir`   | HIR AST, JSON parser, verifier, printer, built-in table              |
| `dialects`      | `dialects/funcy`                 | `funcy` dialect: types and ops (ODS / TableGen)                      |
| `conversions`   | `conversions/`                   | `hirToFuncy` importer, `FuncyToStd`, `FuncyToRuntime` conversions    |
| `transforms`    | `transforms/`                    | optimisation passes on `funcy` and `linalg`                          |
| `pipelines`     | `pipelines/`                     | named pass pipelines (`cpu`, `gpu`, `debug`)                         |
| `targets`       | `targets/`                       | target options, LLVM IR emission, object files                       |
| `runtime`       | `runtime/`                       | `libfuncyrt`, independent of MLIR/LLVM                               |
| `tools`         | `tools/`                         | `funcy-compile` (driver), `funcy-opt` (pass testing tool)            |

Dependencies point only downwards; each directory is a separate CMake library, which enforces the layering (repo already structured in this manner).

Design rules:
1. **Every lowering is an MLIR pass** declared in `Passes.td`, testable in isolation with `funcy-opt`. The only exception is the importer, which is a function (`importProgram(const hir::Program &, MLIRContext &)`) because its input is not MLIR (pattern from MLIR toy example).
2. **Conversions use the MLIR pattern infrastructure** (`RewritePatternSet` + `ConversionTarget` + `TypeConverter`) and expose `populateXxxPatterns(...)`, so the CPU and GPU pipelines reuse the same patterns.
3. **Pipelines are the only place where passes are ordered.** The driver `funcy-opt` and tests run the same registered pipelines.
4. **One built-in table** (`hir/Builtins.def`: name, arity, signature, lowering kind) is shared by the verifier, type inference and lowerings.
5. **One runtime ABI header** (`runtime/funcy_rt.h`), mirrored on the compiler side by a table of runtime function declarations.

### 1.3 Main components description

#### `funcy` dialect

The dialect contains only what upstream dialects cannot express:

| Type                   | Meaning                                    | Lowers to                       |
| :--------------------- | :----------------------------------------- | :------------------------------ |
| `!funcy.lazy<T>`       | possibly unevaluated `T` (thunk)           | `!llvm.ptr` to heap object      |
| `!funcy.data<"Name">`  | evaluated ADT value (tag + fields)         | `!llvm.ptr`, or `i32` for enums |
| `!funcy.fn`            | function value (global function or PAP)    | `!llvm.ptr` to closure object   |
| `!funcy.world`         | IO state token                             | nothing (erased)                |

Main ops: `funcy.func`, `funcy.caf` / `funcy.caf_ref`, `funcy.thunk` / `funcy.force` / `funcy.ready`, `funcy.call`
(saturated known call), `funcy.pap` (partial application), `funcy.apply` (unknown call), `funcy.pack` /
`funcy.match` (constructors and case analysis), `funcy.error`. Purity is expressed with MLIR traits (`Pure` for
value-creating ops, `NoMemoryEffect` + `NotSpeculatable` for ops that may diverge), and usage annotations are kept as
attributes on binders.

### 1.5 User interface vision

The backend has a command-line interface only. It is normally invoked through the `funcyc` driver, which runs the frontend and the backend:

```
funcyc program.fl [--target=cpu|gpu] [-O0..3] [--emit=ir|mlir|llvm] -o program
```

The backend tools can also be used directly:

```
funcy-compile program.ir.json [--target=cpu|gpu] [-O0..3] [--emit=hir|mlir|llvm|obj|exe]
              [--print-ir-after-all] -o program
funcy-opt input.mlir --<pass-name> ...        # run individual passes (development / tests)
```

Errors are reported as MLIR diagnostics, `<location>: error: <message>`, where the location is the JSON path of the offending HIR node (and the source location, once the frontend provides it).

### 1.6 External interfaces

| Interface            | Standard / format                                                   |
| :------------------- | :------------------------------------------------------------------ |
| Input                | HIR as JSON, specified in `ir-design.md`                 |
| Intermediate         | MLIR textual / bytecode format, LLVM IR                             |
| Output               | ELF object files and executables (Linux x86-64)                     |
| GPU code             | NVIDIA PTX / cubin through NVVM, target selected by SM version |
| Runtime ABI          | C ABI (`extern "C"`, fixed-width types) |
| Tensor layout        | MLIR memref descriptor layout, shared by kernels and the runtime    |
| Tests                | LLVM `lit` + `FileCheck`, GoogleTest for unit tests                 |

---

## 2. Justification of Technology Stack Choice

| Module / Component          | Selected Technology                      | Considered Alternatives                       | Justification and Trade-offs                                                                                                                                                                                  |
| :-------------------------- | :--------------------------------------- | :-------------------------------------------- | :------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| **Compiler IR / infra**     | **MLIR (pinned LLVM build)**             | Direct LLVM IR generation, TVM, XLA/StableHLO | Multi-level IR: one infrastructure for functional optimisations, tensor fusion (`linalg`), bufferization and both CPU and GPU code generation. Cost: steep learning curve, unstable C++ API (version pinned). |
| **Implementation language** | **C++17/20**                             | Rust (with MLIR C API bindings)               | MLIR's C++ API is the only complete one (ODS/TableGen, pattern rewriting, pass infrastructure). The frontend stays in Rust; the JSON boundary decouples the two.                                              |
| **Custom dialect**          | **`funcy` dialect (ODS / TableGen)**     | Direct import into `func`/`arith`             | Keeps laziness, partial application, ADTs and effects explicit, so optimisations work on the IR instead of rediscovering properties. Cost: own ops, verifiers and conversions to maintain.                    |
| **Tensor operations**       | **`linalg` + `tensor`**                  | Hand-written kernels, calls to BLAS           | Upstream element-wise fusion, tiling and vectorisation; fused DAGs are the main expected speed-up.                                                                                                            |
| **CPU code generation**     | **MLIR `vector` to LLVM (AVX-512)**      | Relying on LLVM auto-vectorisation only       | Explicit, shape-specialised vectorisation; a scalar build is kept for comparison.                                                                                                                             |
| **GPU code generation**     | **MLIR `gpu` + NVVM (CUDA)**             | Triton, hand-written CUDA, ROCm               | Same pipeline as the CPU up to `linalg`; available hardware is NVIDIA (RTX 4050). Other vendors can be added as separate lowering paths.                                                                      |
| **Handoff format**          | **JSON**                                 | Protocol Buffers, MLIR bytecode, FlatBuffers  | Human-readable and easy to emit from Rust (`serde`) and to debug. Cost: slower parsing, irrelevant at the expected program sizes.                                                                             |
| **Runtime library**         | **C/C++ with C ABI, no MLIR dependency** | Interpreter, managed runtime                  | Small and portable; called directly from generated code; reuses MLIR's CUDA runtime wrappers.                                                                                                                 |
| **Build and tests**         | **CMake + lit/FileCheck + GoogleTest**   | Bazel, custom test scripts                    | Standard for out-of-tree MLIR projects; each pass is tested in isolation on `.mlir` files.                                                                                                                    |

---

## 3. IR Contract

The input contract (handoff IR) is specified in `ir-design.md`. The runtime ABI will be defined in a
single C header, `funcy_rt.h` (planned, not yet in the repository).

---

**Supervisor Signature (Architecture Acceptance):** ............................................ **Date:** 05.11.2026
