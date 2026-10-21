# Stage 1 Document: Requirements Specification and Project Scope

**Engineering (Bachelor's) Degree Project - Faculty of MiNI, WUT**

---

## 1. Document Metadata and Change History

|    Version    |    Date    |        Author         | Description of Change                                        |
| :-----------: | :--------: | :-------------------: | :----------------------------------------------------------- |
| **1.0** | 17.10.2026 | ayopierre, ginup4 | Baseline version, based on the agreed high-level design (`docs/README.md`) |
| **1.1** | 21.10.2026 | ayopierre | Section 4 rewritten from user stories into language-level functional requirements |
| **1.2** | 21.10.2026 | ayopierre | Functional requirements refined (bounded recursion, shape templates, `*` / `.*`, nested tensors), syntax examples added, NFR thresholds revalidated |
| **1.3** | 21.10.2026 | ayopierre | Benchmark conditions simplified; C baseline is simple but fully optimised (auto-vectorised) code |
| **1.4** | 21.10.2026 | ayopierre | Numerical-correctness requirement (NFR-05) and tolerance section removed |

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

1. **Frontend (Rust).** A parser for the Haskell-like, layout-sensitive syntax (functions, lambdas, `let`, `if`, pattern matching, algebraic data types, `newtype`, type aliases, user-defined infix operators). A Hindley-Milner type checker extended with built-in tensor types with **static shapes** and **shape templates**, which reports shape mismatches at compile time.
2. **Primitive types.** The element types `f32`, `f64`, `i32`, `bool`, plus `char` and plain strings, with explicit casts between numeric types. Tensors of any rank (including rank 0) over the numeric/boolean element types, and tensors of tensors.
3. **Effects and IO.** Monadic IO, where side-effecting code is explicitly sequenced and separated from pure code. A built-in display/print operation for every primitive type and for tensors of primitive types.
4. **Multi-file programs.** A simple import mechanism that works like C headers (the imported file's declarations become visible). No module system. A small standard library (e.g. `sum`, `minimum`, `maximum`, `any`, `all`) written in funcylang and imported the same way.
5. **Recursion analysis.** A terminating static check that rejects, with a compile-time error, any function used inside dataflow computation (`map`, `emap`, `zipWith`, `fold`, `generate`) that contains **unbounded** recursion. Bounded recursion is unrolled at compile time.
6. **Frontend → backend IR.** A defined, versioned JSON IR (specified in [`ir-design.md`](ir-design.md)) that carries typed, pure expressions and the program's control structure to the backend.
7. **Dataflow extraction (backend).** Partitioning the program into a **control-flow graph whose nodes contain DAGs** of pure tensor computation. The DAGs are made as large as possible. Conditionals on runtime values, unbounded recursion and IO form the region boundaries.
8. **MLIR code generation** for the built-in tensor-operation set (section 4.3, see also [`overview.md` §5](overview.md#5-tensor-intrinsics) - WIP not avaible in the repo yet):
   * **CPU:** `linalg` → `vector` → LLVM, using AVX-512 where the host supports it.
   * **GPU:** a single architecture: NVIDIA via the MLIR `gpu` → `nvvm` path (PTX/cubin).
9. **Runtime.** Control flow, CFG traversal and the host code are generated as ordinary LLVM IR (not interpreted). They are linked against a minimal C++ runtime library that provides memory management (allocation, release, lazy-value caches), host↔device transfers, kernel launch and IO primitives.
10. **CLI.** A single command (a shell script is acceptable) that runs all compilation steps and produces a native executable: `funcyc program.fl --target=cpu|gpu -o program`.
11. **Evaluation.** Benchmarks comparing funcylang against simple, compiler-optimised (auto-vectorised) C, and against NumPy and PyTorch, on matmul and multi-operation tensor workloads. CPU and consumer GPU (RTX 4050) results.

### 3.2. Out of Scope (Future Work)

1. **Speculative execution** of control-flow-graph blocks, based on runtime statistics and free hardware capacity.
2. **C/C++ interoperability**: foreign calls treated as effectful operations, in the same way as IO.
3. **Language Server Protocol (LSP)** support for editors.
4. **More hardware targets**: AMD GPUs (ROCm/ROCDL), and **HDL generation**, where CFG nodes become hardware blocks that communicate through FIFOs.
5. **Forward-mode automatic differentiation** through dual numbers for tensor intrinsics.
6. **Symbolic and dynamic dimensions**: arithmetic on shape-template parameters (e.g. `[n * m]`) and shapes known only at runtime.
7. **Tensors of user-defined element types**, with programmer-supplied display functions.
8. **Unbounded recursion in dataflow functions**: replacing the MVP compile error with a warning plus a non-optimised CPU fallback.
9. **Type classes and element-type templates** (one function for both `f32` and `f64` tensors).
10. **Advanced element access**: slicing, concatenation and stacking of tensors.

---

## 4. Functional Requirements

> **Note:** The surface syntax follows Haskell (layout-sensitive, `::` type signatures, `\x ->` lambdas, `do` notation).
> The code snippets below show the intended syntax. Built-in names may still change in the language reference.

Each requirement is stated as a property of the language or its compiler, followed by acceptance criteria that can be
checked with a test program. Unless stated otherwise, "compile-time error" means: no executable is produced, the
compiler exits with a non-zero code, and the diagnostic follows NFR-07.

### 4.1. Core Language

#### **FR-01: Haskell-like Syntax**

* **Requirement:** The language uses Haskell as the syntactic reference: layout-sensitive top-level definitions,
  optional type signatures, lambdas, `let` / `where` bindings, `if`-expressions, pattern matching, algebraic data types,
  `newtype`, type aliases and user-defined infix operators.

```haskell
data Shape = Circle f64 | Rect f64 f64

area :: Shape -> f64
area (Circle r) = 3.14159 * r * r
area (Rect w h) = w * h

clamp lo hi x = if x < lo then lo else if x > hi then hi else x
```

* **Acceptance criteria:**
  * A test program using each listed construct compiles and produces the expected output.
  * A syntactically invalid program is rejected with a compile-time error pointing to the offending token.

#### **FR-02: Static Typing with Type Inference**

* **Requirement:** Every expression has a type known at compile time. Types are inferred (Hindley-Milner with
  let-polymorphism), so type signatures are optional; when given, they are checked against the inferred type. There are
  no type classes: built-in operators (`+`, `==`, `print`, ...) are overloaded over the primitive and tensor types
  directly by the type checker.
* **Acceptance criteria:**
  * A program without any type signatures compiles if it is well-typed (e.g. `clamp` above is inferred).
  * Applying a function to an argument of the wrong type (e.g. `f32` where `bool` is expected) is a compile-time error
    that shows the expected and actual types.
  * No program accepted by the type checker fails at runtime with a type error.

#### **FR-03: Primitive Types and Casts**

* **Requirement:** The language provides the scalar types `f32`, `f64`, `i32` and `bool`, as well as `char` and
  strings, with the usual arithmetic, comparison and logical operators. Conversions between numeric types are explicit
  (built-in casts); there are no implicit conversions. Casts apply to scalars and, element-wise, to tensors.

```haskell
half :: i32 -> f64
half n = toF64 n / 2.0
```

* **Acceptance criteria:**
  * Each operator on each applicable scalar type gives the same result as the equivalent C expression.
  * `toF64 (3 :: i32)` is `3.0`; `toI32 (2.7 :: f32)` truncates towards zero as in C.
  * Mixing `i32` and `f64` operands without a cast (`n / 2.0`) is a compile-time error.

#### **FR-04: Immutable Values**

* **Requirement:** All bindings are immutable (every name is assigned exactly once, in SSA form). The language has no
  mutable variables and no in-place update of tensors; every tensor operation returns a new value.
* **Acceptance criteria:** Re-binding a name in the same scope is a compile-time error; shadowing in a nested `let` is
  allowed and does not affect the outer binding.

### 4.2. Tensor Types

#### **FR-05: Tensor Type with Static Shapes**

* **Requirement:** The language has a built-in type `Tensor e [d₁, …, dₙ]`. The element type `e` is `f32`, `f64`, `i32`,
  `bool` or another tensor type (tensors of tensors). The shape is a list of positive compile-time constants of any rank
  `n ≥ 0`; `Tensor e []` is a rank-0 tensor holding exactly one element. Two tensor types are equal only if their element
  types and shapes are equal. The shape is written when a tensor is declared; afterwards the shapes of all expressions
  are inferred.

```haskell
weights :: Tensor f32 [2, 3]
weights = [[1.0, 2.0, 3.0],
           [4.0, 5.0, 6.0]]

scaled = weights .* 2.0            -- inferred: Tensor f32 [2, 3]

rows :: Tensor (Tensor f32 [3]) [2]   -- a tensor of 2 tensors of 3 elements
rows = map (\x -> fill @[3] x) (fill @[2] 1.0)
```

* **Acceptance criteria:**
  * A function with the signature `Tensor f32 [512, 256] -> Tensor f32 [512, 256]` accepts a `Tensor f32 [512, 256]`
    and rejects a `Tensor f32 [256, 512]` or a `Tensor f64 [512, 256]` with a compile-time error.
  * In a program where only the input tensors are annotated, every intermediate expression gets a concrete shape.
  * `map` over a tensor with a function that returns a tensor produces a nested tensor
    (`Tensor (Tensor f32 [3]) [2]`), which can be printed and passed to further `map`s.
  * Every compile-time error involving tensor types prints the full shapes of the tensors involved.

#### **FR-06: Shape Templates**

* **Requirement:** A function may be written once for many shapes using shape parameters (lowercase names inside a
  shape). Shape parameters are bound at compile time at every call site, either by inference from the argument types
  or explicitly with `@[…]`. A shape parameter is a name or a constant; it cannot be an expression (`[n + 1]` and
  `[n * m]` are not allowed). Each distinct instantiation is compiled separately. Templates over element types are not
  part of the MVP.

```haskell
relu :: Tensor f32 [n, m] -> Tensor f32 [n, m]
relu t = map (\x -> if x > 0.0 then x else 0.0) t

a = relu weights                     -- n = 2, m = 3 inferred
z = zeros @[4, 4] :: Tensor f32 [4, 4]  -- explicit shape argument
```

* **Acceptance criteria:**
  * `relu` applied to a `Tensor f32 [2, 3]` and to a `Tensor f32 [128, 64]` in the same program compiles and both
    results are correct.
  * A signature `Tensor f32 [n, n] -> …` applied to a `Tensor f32 [2, 3]` is a compile-time error showing the
    conflicting bindings of `n`.
  * A shape containing an arithmetic expression is a compile-time (syntax) error.

#### **FR-07: Tensor Construction**

* **Requirement:** Tensors can be created from literals (nested `[…]`), and with the built-in constructors `fill`,
  `zeros`, `ones`, `iota` (consecutive integers along a rank-1 tensor) and `generate` (a value computed from each index).
  Tensors can also be read from a file or standard input in IO code. Square brackets are reserved for tensors; any
  list type uses a different notation.

```haskell
a = fill @[3, 3] 7.0                           -- all elements 7.0
i = iota @[5] :: Tensor i32 [5]                -- [0, 1, 2, 3, 4]
eye = generate @[3, 3] (\(r, c) -> if r == c then 1.0 else 0.0)

main = do
  t <- readTensor "input.txt" :: IO (Tensor f32 [128, 128])
  print (t .* 2.0)
```

* **Acceptance criteria:**
  * Each constructor produces the expected values and type; the printed result matches the specification.
  * A literal whose nesting or row lengths do not match the declared shape is a compile-time error.
  * Reading a file whose contents do not match the declared shape is a runtime error with a clear message.

### 4.3. Tensor Operations

#### **FR-08: Element-wise Operations**

* **Requirement:** Two tensors of the same element type and the same shape can be combined element-wise with `+`, `-`,
  `.*` (Hadamard product), `./` (division) and the comparisons `.==`, `./=`, `.<`, `.<=`, `.>`, `.>=` (which return a
  `Tensor bool` of the same shape). `zipWith f a b` combines two tensors of the same shape with any function `f`. A
  scalar operand is treated as a tensor of shape `[1]` and combined with every element of the other operand. No other
  broadcasting is performed.

```haskell
c = a + b          -- element-wise sum
h = a .* b         -- Hadamard product
m = a .> b         -- Tensor bool, same shape
s = a .* 0.5       -- scalar applied to every element
d = zipWith (\x y -> x * x + y) a b
```

* **Acceptance criteria:**
  * For `a, b : Tensor f32 [4, 4]`, every element of `a + b`, `a .* b` and `zipWith f a b` equals the result of the
    scalar operation on the corresponding elements.
  * `a + 1.0` adds `1.0` to every element.
  * Combining tensors of different shapes (e.g. `[4, 4]` with `[4]`) or different element types is a compile-time error.

#### **FR-09: Tensor Multiplication**

* **Requirement:** `a * b` is tensor multiplication: it contracts the last axis of `a` with the first axis of `b`
  (`Tensor e [a…, k] -> Tensor e [k, b…] -> Tensor e [a…, b…]`). For rank-2 operands this is matrix multiplication;
  for rank-1 operands it is the dot product (a rank-0 result). The generic form `contract @[axes of a] @[axes of b] a b`
  contracts any number of chosen axis pairs; with empty axis lists it is the outer product. Result shapes are computed
  by the type checker.

```haskell
x :: Tensor f32 [512, 256]
w :: Tensor f32 [256, 128]
y = x * w                                   -- Tensor f32 [512, 128]

q = contract @[1, 2] @[0, 1] p r            -- p : [4, 5, 6], r : [5, 6, 7]  =>  [4, 7]
```

* **Acceptance criteria:**
  * `x * w` above has type `Tensor f32 [512, 128]` and its values match a NumPy `matmul` reference up to floating-point rounding.
  * `contract` results match `numpy.tensordot` with the same axes up to floating-point rounding.
  * `x * v` with `v : Tensor f32 [128, 128]` is a compile-time error that names the operation and both operand shapes.

#### **FR-10: Transposition**

* **Requirement:** `transpose` swaps the axes of a rank-2 tensor (`[m, n] -> [n, m]`) and turns a rank-1 tensor into a
  column (`[n] -> [n, 1]`). The generic form `permute @[p₀, …, pₙ₋₁] t` reorders the axes of a rank-n tensor so that
  result axis `i` is input axis `pᵢ`.

```haskell
tT = transpose weights              -- Tensor f32 [3, 2]
u  = permute @[2, 0, 1] p           -- p : [4, 5, 6]  =>  [6, 4, 5]
```

* **Acceptance criteria:**
  * For `a : Tensor i32 [2, 3]`, element `(j, i)` of `transpose a` equals element `(i, j)` of `a`, and
    `transpose (transpose a)` equals `a`.
  * `permute` results match `numpy.transpose` with the same axes.
  * A permutation that is not a permutation of `0 … n-1` is a compile-time error.

#### **FR-11: Reshaping**

* **Requirement:** `reshape` casts a tensor to a different shape, possibly of a different rank, if both shapes have the
  same number of elements. The row-major order of elements is preserved. The target shape comes from a type annotation
  or an explicit `@[…]` argument.

```haskell
v = reshape @[6] weights            -- Tensor f32 [6]
s = reshape @[] (fill @[1] 3.0)     -- rank-0 tensor
```

* **Acceptance criteria:**
  * Reshaping `Tensor f32 [2, 3, 4]` to `[6, 4]` or `[24]` compiles, and the row-major sequence of elements is unchanged.
  * Reshaping `Tensor f32 [2, 3]` to `[4, 2]` (6 ≠ 8 elements) is a compile-time error that shows both shapes and both
    element counts.

#### **FR-12: Map**

* **Requirement:** `map f t` applies a function `f : a -> b` to every element of `t : Tensor a s` and returns a
  `Tensor b s` of the same shape. `f` may be a named function, a lambda or a partially applied function, and may change
  the element type (including returning a tensor). The applications are independent, so the compiler may run them in
  parallel. `f` is subject to FR-17.

```haskell
layer :: Tensor f32 [512, 256] -> Tensor f32 [256, 128] -> Tensor f32 [512, 128]
layer x w = map relu1 (x * w)
  where relu1 v = if v > 0.0 then v else 0.0
```

* **Acceptance criteria:**
  * `map (\x -> x * 2.0) t` doubles every element of `t`.
  * `map (\x -> x > 0.0) t` on a `Tensor f32 [4, 4]` has type `Tensor bool [4, 4]`.
  * `layer` compiles for both targets and its output matches a NumPy reference up to floating-point rounding.

#### **FR-13: Enumerable Map**

* **Requirement:** `emap f t` applies `f` to every element of `t : Tensor a [d₁, …, dₙ]` together with that element's
  index, given as an n-tuple of `i32` (one component per axis, so the tuple size equals the rank of `t`), and returns a
  tensor of the same shape built from the results. `f` is subject to FR-17.

```haskell
diag :: Tensor i32 [n, n] -> Tensor i32 [n, n]
diag t = emap (\(i, j) x -> if i == j then x else 0) t
```

* **Acceptance criteria:**
  * `diag` keeps the diagonal and zeroes all other elements.
  * For a rank-3 tensor, a function taking a 2-tuple index is a compile-time type error.

#### **FR-14: Reductions**

* **Requirement:** The built-in `fold f z t` reduces all elements of `t` to one value with a binary function `f` and its
  identity element `z`. `f` must be associative, because the elements may be combined in any order and in parallel.
  `f` is subject to FR-17. The standard library provides `sum`, `product`, `minimum`, `maximum` (numeric tensors) and
  `any`, `all` (boolean tensors), written in funcylang on top of `fold` and imported like any other file (FR-20).

```haskell
import "std/reduce.fl"

total = sum t                -- defined as fold (+) 0.0
prod  = fold (*) 1.0 t       -- scalar (*) as the combining function
```

* **Acceptance criteria:**
  * For `t : Tensor f32 [1024, 1024]`, `sum t` has type `f32` and matches a NumPy reference up to floating-point rounding.
  * `fold (+) 0 t` on a `Tensor i32` is exact (with two's-complement wrap-around on overflow).
  * `any m` and `all m` give the correct results for a `Tensor bool`.

#### **FR-15: Element Access**

* **Requirement:** A single element can be read by index with `t ! (i₁, …, iₙ)`. If all indices are constants, bounds
  are checked at compile time; otherwise they are checked at runtime. Slicing, concatenation and stacking are not part
  of the MVP.

```haskell
corner = weights ! (1, 2)           -- 6.0
```

* **Acceptance criteria:**
  * Indexing returns the element at the given position.
  * A constant out-of-bounds index is a compile-time error; a runtime out-of-bounds index stops the program with an
    error message containing the source location, the index and the shape.

#### **FR-16: Composition of Tensor Operations**

* **Requirement:** All tensor operations (FR-07 - FR-15) are ordinary pure functions and operators. They can be freely
  composed, partially applied, passed as arguments and used inside user-defined functions.
* **Acceptance criteria:** A program that chains at least three different tensor operations (e.g.
  `sum (relu (transpose a * b))`) compiles, and its result matches a NumPy reference up to floating-point rounding.

### 4.4. Recursion in Dataflow Computation

#### **FR-17: Only Bounded Recursion in Dataflow Functions**

* **Requirement:** Every function that becomes part of dataflow computation - a function passed to `map`, `emap`,
  `zipWith`, `fold` or `generate`, and every function it calls, directly or transitively - may contain only **bounded
  recursion**: recursion whose depth is fixed at compile time because each recursive call decreases an argument that
  is a compile-time constant (a literal or a shape parameter). Such recursion is fully unrolled. Any other (unbounded)
  recursion in a dataflow function, direct or mutual, is a compile-time error reported by the type-checking layer.
  Values captured from outside the function are not affected: they are computed before the dataflow region runs.

```haskell
power :: i32 -> f32 -> f32
power 0 x = 1.0
power k x = x * power (k - 1) x

fact n = if n == 0 then 1 else n * fact (n - 1)

ok  = map (power 3) t      -- bounded: k = 3 is a constant, unrolled to x * x * x
bad = map fact t           -- error: fact is unboundedly recursive
```

* **Acceptance criteria:**
  * `map fact t` is a compile-time error that names `fact`, shows the recursive call chain (for mutual recursion, the
    whole cycle) and points to the `map` call. The same holds for `emap`, `zipWith`, `fold` and `generate`.
  * `map (power 3) t` compiles and gives the same results as `map (\x -> x * x * x) t`.
  * A dataflow function that only calls non-recursive functions compiles and runs as a parallel kernel.
  * A recursive function used only outside dataflow (e.g. in IO code or on scalars between tensor operations) is
    accepted.

### 4.5. Portability Between CPU and GPU

#### **FR-18: Target-Independent Source Code**

* **Requirement:** The same source program compiles for the CPU and for the GPU without any change. The language has
  no target-specific constructs, annotations, placement hints or pragmas. The target is selected only by the compiler
  flag `--target=cpu|gpu`.
* **Acceptance criteria:**
  * Every program in the test suite compiles for both targets from the same unchanged source file.
  * A program is accepted for `--target=gpu` if and only if it is accepted for `--target=cpu`, and every rejected
    program gets the same diagnostics for both targets.
  * A GPU executable started on a machine without a usable CUDA device exits with a clear error message (not a crash).

### 4.6. Effects, Program Structure and Toolchain

#### **FR-19: Entry Point and Monadic IO**

* **Requirement:** Every program defines `main`. Side effects are only possible in monadic IO code (`do` notation),
  which is explicitly sequenced and separated from pure code by the type system; `main` has type `IO ()` when the
  program performs IO. A built-in `print` exists for every primitive type and for tensors of primitive types (printed
  in a nested-bracket format). Command-line arguments are available in IO code.

```haskell
main :: IO ()
main = do
  args <- getArgs
  print (42 :: i32)
  print "hello"
  print weights
```

* **Acceptance criteria:**
  * A `main` that prints an `i32`, an `f64`, a `bool`, a string and a `Tensor f32 [2, 3]` produces all five values on
    standard output in program order.
  * Calling `print` from a pure function is a compile-time type error.
  * A program without `main` is a compile-time error.

#### **FR-20: Multi-file Programs and Standard Library**

* **Requirement:** A source file can import another `.fl` file with `import "path.fl"`, which makes the imported file's
  declarations visible (like C headers). There is no module system. The standard library is a set of `.fl` files
  shipped with the compiler and imported the same way.
* **Acceptance criteria:** If `main.fl` contains `import "linalg.fl"` and `linalg.fl` defines `relu`, then `relu` can
  be used in `main.fl`. A missing file or a duplicate definition is a compile-time error with its location.

#### **FR-21: Single-command Compilation**

* **Requirement:** A single command compiles a program to a native executable:
  `funcyc program.fl --target=cpu|gpu -o program`.
* **Acceptance criteria:** For a well-typed program, the command exits with code `0` and produces an executable that
  runs without any further steps.

---

## 5. Quantifiable Non-Functional Requirements (NFRs)

> Thresholds marked *(proposed)* are initial targets set by the authors. They will be confirmed after the first
> end-to-end benchmarks. The benchmark method is defined in section 5.1.

|        ID        | Category                              | Target Quantifiable Metric                                                                                                                                                                                              | Verification Method                         |
| :--------------: | :------------------------------------ | :---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | :------------------------------------------ |
| **NFR-01** | **CPU performance vs. C**       | On multi-operation tensor workloads (several chained tensor operations on large tensors), the funcylang CPU binary is **faster than** an equivalent C implementation written in a simple, idiomatic way: plain loops, one per operation, no manual fusion and no hand-optimisation. The C code is compiled with full optimisation and auto-vectorisation enabled (`clang -O3 -march=native`). | Benchmark suite (5.1) |
| **NFR-02** | **CPU performance vs. frameworks** | On the same workloads, funcylang is competitive with NumPy and PyTorch (CPU): its runtime is within **2×** of theirs *(proposed)*. A single large matrix multiplication is reported, but it is not a pass/fail criterion, since the frameworks call tuned BLAS libraries. | Benchmark suite (5.1) |
| **NFR-03** | **Vectorisation**               | The generated CPU code uses SIMD instructions (AVX-512 where the CPU supports it). On element-wise workloads, the vectorised build is measurably faster than a scalar build of the same program. | Benchmark suite (5.1), inspection of generated code |
| **NFR-04** | **GPU performance**             | On large, compute-heavy workloads (e.g. multiplication of large tensors followed by element-wise operations), the GPU build on an RTX 4050 is faster than the funcylang CPU build, including host↔device transfers. Transfer time is reported separately. | Benchmark suite (5.1), `nsys` timings |
| **NFR-06** | **Compiler termination**        | Type checking, recursion analysis, shape-template instantiation and DAG extraction terminate on every input: the unbounded-recursion check is a linear-time call-graph SCC analysis, and bounded-recursion unrolling and template instantiation stop at a fixed depth limit (default 1024 *(proposed)*) with a compile-time error. No program in the test suite runs into the CI compile timeout of 60 s. | Algorithm design review, CI timeout |
| **NFR-07** | **Diagnostics quality**         | 100% of syntax, type, shape and recursion errors in the negative test suite report `file:line:column` and a short excerpt of the offending source. Shape errors additionally print both shapes. | Golden-output negative tests |
| **NFR-08** | **Build reproducibility**       | The exact LLVM/MLIR commit, Rust toolchain and CUDA version are recorded in the repository. A clean build following `README.md` succeeds on Ubuntu 24.04 LTS without manual steps beyond installing those dependencies. | Clean-machine / CI build |

### 5.1. Benchmark Method

* All variants (funcylang, C, NumPy, PyTorch) implement the same computation, run on the same machine with the same
  inputs, and use comparable settings (in particular the same number of threads).
* Every baseline is built or run with its normal optimisations enabled; no baseline is deliberately weakened.
* Results are reported as the median of repeated runs, together with the hardware and compiler versions used.

---

## 6. Glossary

| Term                                 | Definition                                                                                                                                                                                                 |
| :----------------------------------- | :--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **APD (Archiwum Prac Dyplomowych)**  | The WUT thesis archive: the official portal for thesis submission, anti-plagiarism verification and archiving.                                                                                         |
| **Bounded recursion**                | Recursion whose depth is fixed at compile time, because each recursive call decreases a compile-time constant argument (a literal or a shape parameter). It can be fully unrolled and is allowed in dataflow functions. |
| **Unbounded recursion**              | Any recursion that is not bounded. It is a compile-time error inside dataflow functions (FR-17) and a region boundary elsewhere.                                                                           |
| **CFG (Control-Flow Graph)**         | A graph whose nodes are regions of computation and whose edges are possible transfers of control. In funcylang, every CFG node holds a DAG, and control moves between nodes based on the DAG results.           |
| **DAG (Directed Acyclic Graph)**     | The representation of a pure computation without control flow. Nodes are operations, edges are data dependencies.                                                                                          |
| **DAGable expression**               | An expression that can be represented as a DAG: pure, free of data-dependent control flow and free of unbounded recursion. Functions passed to `map`, `emap`, `zipWith`, `fold` or `generate` must be DAGable.         |
| **Dataflow graph**                   | A computation model in which operations run as soon as their inputs are available. Here it is used as a synonym for the DAG inside a CFG node.                                                          |
| **MLIR**                             | Multi-Level Intermediate Representation: an LLVM sub-project and compiler infrastructure for building IRs at many abstraction levels, connected by lowering passes.                                         |
| **Dialect (MLIR)**                   | A named set of MLIR operations and types at a given abstraction level, e.g. `linalg`, `vector`, `gpu`, `llvm`.                                                                                                |
| **Enumerable map (`emap`)**          | A parallel loop over the elements of a tensor that passes **both the index (as a tuple) and the value** of each element to a DAGable function. The function's results form a new tensor.                  |
| **Hadamard product (`.*`)**          | Element-wise multiplication of two tensors of the same shape.                                                                                                                                             |
| **Hindley-Milner (HM)**              | A type system and inference algorithm for polymorphic functional languages. Funcylang extends it with tensor types carrying static shapes.                                                                    |
| **Lowering**                         | Translating IR from a higher abstraction level to a lower one, e.g. `linalg` → loops → LLVM IR.                                                                                                            |
| **`linalg`**                         | The MLIR dialect for structured linear-algebra operations (`matmul`, `generic`, element-wise ops) that supports tiling, fusion and vectorisation.                                                           |
| **MVP (Minimum Viable Product)**     | The minimal functional scope that meets all foundational requirements for project evaluation and defense.                                                                                             |
| **NVVM / PTX**                       | NVIDIA's LLVM-based IR and its virtual GPU assembly language. They are the targets of the MLIR `gpu` → `nvvm` lowering.                                                                                       |
| **Shape template**                   | A function whose type contains shape parameters (e.g. `Tensor f32 [n, m]`). It is instantiated at compile time for every concrete shape it is used with.                                                   |
| **Static shape**                     | A tensor shape whose rank and every dimension are compile-time constants written in (or inferred into) the type, e.g. `Tensor f32 [512, 256]`.                                                           |
| **Tensor contraction / multiplication (`*`)** | Summing products over pairs of axes of two tensors. `*` contracts the last axis of the left operand with the first axis of the right one; for matrices this is matrix multiplication.          |
| **Tensor shape**                     | The list of dimension sizes of a tensor. Its length is the rank; rank 0 means a single element.                                                                                                          |
| **Tree IR / handoff IR**             | The typed, JSON-serialised IR emitted by the Rust frontend and consumed by the C++/MLIR backend. Specified in `ir-design.md`.                                                                              |
| **Vectorisation**                    | Executing one instruction on several data elements at once with SIMD registers (here: AVX-512 on x86-64).                                                                                                  |

---

## 7. Preliminary Risk Register and Role Allocation

*(Detailed Risk Register and RACI Matrix are defined in dedicated documents: [`management/risk-register-and-contingency.md`](../management/risk-register-and-contingency.md) and [`management/team-charter-and-raci.md`](../management/team-charter-and-raci.md).)*

---

## 8. Formal Supervisor Acceptance

* [ ] **Scope and MVP Sign-off:** The supervisor has approved the project scope.

**Supervisor Signature:** ............................................................ **Date:** ....................
