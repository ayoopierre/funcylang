# Builtins
Builtins are the operations the compiler provides directly. In HIR a builtin is a *blt* expression (see [`ir-design.md`](ir-design.md#blt)). It always appears as the callee of a saturated *app*. In source code it is written as `#name`.

This file is the specification of the builtins, for the frontend that emits them and the backend that implements them. An unknown name is rejected by `funcy-import` with `unknown builtin '<name>'`.

**Status.** A builtin is *implemented* when it compiles to an executable with correct results. Everything in the sections [Scalar and element-wise](#scalar-and-element-wise), [Tensor](#tensor) and [IO](#io) is implemented, apart from the gaps listed there. [New tensor builtins](#new-tensor-builtins) lists the planned ones, each with its own status.

## Typing rule
Builtin names are **overloaded**: one name per operation, not one name per type. `add` adds two `i32`, two `f64` or two tensors of the same shape. The frontend type checks every use, and the *blt* expression carries the `function` type of **that use**. The backend does no inference. The result type of the use is stamped on the funcy op, and the lowering picks the concrete instruction from it (e.g. `arith.addi` vs `arith.addf`).

Notation used below:

| symbol | meaning |
| ------ | ------- |
| `s` | a scalar: `i1`, `i8`, `i32`, `i64`, `f32`, `f64` |
| `n` | a numeric scalar: `i8`, `i32`, `i64`, `f32`, `f64` |
| `int` | an integer scalar: `i8`, `i32`, `i64` |
| `T` | a scalar `s` or a tensor `tensor<S x s>` |
| `B` | `i1` or `tensor<S x i1>` |
| `S` | a static shape, e.g. `2x3` |
| `p`, `q` | a single static dimension |
| `e`, `a`, `b`, `c` | any scalar type; `a`, `b` and `c` may differ |
| `i32…` | one `i32` per dimension of the tensor |

**Shapes** are static. Every dimension is at least 1 and the rank is at most 2. A result shape that does not follow from the operands (`reshape`, `slice`, `fill`, `iota`, `generate`) is taken from the result type of the use, so no builtin needs a shape argument.

**Element-wise** builtins applied to tensors work per element. Both operands must have **the same shape and element type**. There is no implicit broadcasting: `a .* 0.5` is `hadamard a (fill 0.5)`, see [What the frontend emits](#what-the-frontend-emits). Until `fill` is implemented, use `map`.

## Scalar and element-wise
| name | arity | HIR type of the use | funcy op | lowering | notes |
| ---- | ----- | ------------------- | -------- | ---------------------- | ----- |
| `add` | 2 | `(T, T) -> T`, numeric | `funcy.add` | `arith.addi` / `arith.addf` | integers wrap around |
| `sub` | 2 | `(T, T) -> T`, numeric | `funcy.sub` | `arith.subi` / `arith.subf` | |
| `mul` | 2 | `(n, n) -> n` | `funcy.mul` | `arith.muli` / `arith.mulf` | **scalars only**: use `hadamard` or `matmul` for tensors |
| `div` | 2 | `(T, T) -> T`, numeric | `funcy.div` | `arith.divsi` / `arith.divf` | integer division truncates towards zero (as in C); division by zero is not checked |
| `rem` | 2 | `(T, T) -> T`, integer | `funcy.rem` | `arith.remsi` | sign follows the dividend (as in C) |
| `neg` | 1 | `T -> T`, numeric | `funcy.neg` | `0 - x` / `arith.negf` | |
| `min` | 2 | `(T, T) -> T`, numeric | `funcy.min` | `arith.minsi` / `arith.minimumf` | |
| `max` | 2 | `(T, T) -> T`, numeric | `funcy.max` | `arith.maxsi` / `arith.maximumf` | |
| `eq` | 2 | `(T, T) -> B` | `funcy.eq` | `arith.cmpi eq` / `arith.cmpf oeq` | also on `i1` and `i8` (characters) |
| `ne` | 2 | `(T, T) -> B` | `funcy.ne` | `arith.cmpi ne` / `arith.cmpf une` | |
| `lt` | 2 | `(T, T) -> B`, numeric | `funcy.lt` | `arith.cmpi slt` / `arith.cmpf olt` | |
| `le` | 2 | `(T, T) -> B`, numeric | `funcy.le` | `arith.cmpi sle` / `arith.cmpf ole` | |
| `gt` | 2 | `(T, T) -> B`, numeric | `funcy.gt` | `arith.cmpi sgt` / `arith.cmpf ogt` | |
| `ge` | 2 | `(T, T) -> B`, numeric | `funcy.ge` | `arith.cmpi sge` / `arith.cmpf oge` | |
| `and` | 2 | `(B, B) -> B` | `funcy.and` | `arith.andi` | strict: evaluates both operands |
| `or` | 2 | `(B, B) -> B` | `funcy.or` | `arith.ori` | strict: evaluates both operands |
| `not` | 1 | `B -> B` | `funcy.not` | `arith.xori x, true` | |
| `cast` | 1 | `T -> U`, numeric, same shape | `funcy.cast` | `arith.ext*/trunc*/sitofp/fptosi` | target = result type of the use; float → int truncates towards zero; a value that does not fit is not checked |

A comparison of tensors gives a `tensor<S x i1>` of the same shape. It is element-wise, not a reduction to `i1`. A reduction is written with `fold`.

## Tensor
| name | arity | HIR type of the use | funcy op | lowering | notes |
| ---- | ----- | ------------------- | -------- | ---------------------- | ----- |
| `hadamard` | 2 | `(tensor<S x n>, tensor<S x n>) -> tensor<S x n>` | `funcy.hadamard_prod` | `arith.muli` / `arith.mulf` on tensors → `linalg.generic` | element-wise product (`.*`) |
| `matmul` | 2 | `(tensor<A x k x n>, tensor<k x B x n>) -> tensor<A x B x n>` | `funcy.matmul` | `linalg.matmul` / `matvec` / `vecmat` / `dot` | contracts the last axis of the first operand with the first axis of the second (FR-09); see the table below |
| `transpose` | 1 | `tensor<p x q x e> -> tensor<q x p x e>` | `funcy.transpose` | `linalg.transpose [1, 0]` | rank 2 only |
| `reshape` | 1 | `tensor<S x e> -> tensor<S' x e>` | `funcy.reshape` | `tensor.reshape` / `expand_shape` / `collapse_shape` | `S'` comes from the result type; both shapes have the same number of elements; row-major order is kept |
| `cast` | 1 | `tensor<S x n> -> tensor<S x m>` | `funcy.cast` | element-wise `arith` cast | the scalar `cast` applied per element |
| `slice` | 1 + rank | `(tensor<S x e>, i32, …, i32) -> tensor<S' x e>` | `funcy.slice` | `tensor.extract_slice` | one `i32` offset per dimension (runtime values), sizes = `S'` from the result type, stride 1; bounds are checked at runtime |
| `map` | 2 | `((a) -> b, tensor<S x a>) -> tensor<S x b>` | `funcy.map` | `linalg.generic` that calls the function | applies `f` to every element; `b` must be a scalar |
| `fold` | 3 | `((e, e) -> e, e, tensor<S x e>) -> e` | `funcy.fold` | `linalg.reduce` | `fold f z t`: `f` must be associative **and commutative**, and `z` its identity, because elements may be combined in any order and `z` may be used more than once (FR-14) |

**`matmul` by rank:**

| operands | result | operation | status |
| -------- | ------ | --------- | ------ |
| `[m, k]`, `[k, n]` | `[m, n]` | matrix product | implemented |
| `[k]`, `[k]` | `[]` | dot product | implemented |
| `[m, k]`, `[k]` | `[m]` | matrix times vector | **planned**: imported, but the lowering rejects it |
| `[k]`, `[k, n]` | `[n]` | vector times matrix | **planned**: imported, but the lowering rejects it |

**Other gaps:**
- `cast` to the same type, e.g. `f32` to `f32`, crashes the compiler. Until this is fixed, do not emit it.
- `slice` stops a program with `cf.assert` when an offset is out of bounds. It should report the error through `funcy_rt_error`, like `index`.
- `transpose`, `hadamard`, the comparisons and `cast` have no verifier, so wrong operand types are found late or not at all.

`transpose` of a rank-1 tensor (FR-10: `[n]` to `[n, 1]`) is a `reshape`.

`sum`, `product`, `minimum`, `maximum`, `any` and `all` are not builtins. They are library functions defined with `fold`.

## New tensor builtins
Listed in the order of implementation.

| name                                    | arity    | HIR type of the use                                                      | lowering                                         | status  |
| --------------------------------------- | -------- | ------------------------------------------------------------------------ | ------------------------------------------------ | ------- |
| [`fill`](#fill)                         | 1        | `(e) -> tensor<S x e>`                                                   | `linalg.fill`                                    | planned |
| [`zipWith`](#zipwith)                   | 1 + k    | `((a1, …, ak) -> c, tensor<S x a1>, …, tensor<S x ak>) -> tensor<S x c>` | `linalg.generic`, `k` inputs                     | planned |
| [`index`](#index)                       | 1 + rank | `(tensor<S x e>, i32…) -> e`                                             | bounds check, `tensor.extract`                   | planned |
| [`fold_rows`](#fold_rows-and-fold_cols) | 3        | `((e, e) -> e, e, tensor<p x q x e>) -> tensor<p x e>`                   | `linalg.generic`, reduces dimension 1            | planned |
| [`fold_cols`](#fold_rows-and-fold_cols) | 3        | `((e, e) -> e, e, tensor<p x q x e>) -> tensor<q x e>`                   | `linalg.generic`, reduces dimension 0            | planned |
| [`outer`](#outer)                       | 2        | `(tensor<p x n>, tensor<q x n>) -> tensor<p x q x n>`                    | `linalg.generic`                                 | planned |
| [`iota`](#iota)                         | 1        | `(i32) -> tensor<p x i32>`                                               | `linalg.generic` + `linalg.index`                | planned |
| [`generate`](#generate)                 | 1        | `((i32…) -> e) -> tensor<S x e>`                                         | `linalg.generic` without inputs + `linalg.index` | planned |
| [`emap`](#emap)                         | 2        | `((i32…, a) -> b, tensor<S x a>) -> tensor<S x b>`                       | `linalg.generic` + `linalg.index`                | planned |
| [`print`](#print)                       | 2        | `(world, T) -> world`                                                    | runtime call                                     | planned |

The funcy op has the name of the builtin, e.g. `funcy.fold_rows`.

### fill
`fill x` is a tensor with every element equal to `x`. Any rank, including 0.
- `x` is an ordinary value, **not necessarily a constant**: `t .* s` with a scalar `s` is `hadamard t (fill s)`.
- `zeros` and `ones` are library functions: `fill 0`, `fill 1`.

### zipWith
`(zipWith f t1 … tk)[i, j] = f t1[i, j] … tk[i, j]`, for any `k >= 1`.
- All tensors have the same shape, but may have different element types. `c` must be a scalar.
- `f` takes exactly `k` arguments. As with `slice`, the number of arguments in the *app* gives `k`.
- `zipWith f t` is the same as `map f t`; the frontend emits `map`.
- The use is saturated as always, so the type checker has to know `k`. The simplest way is one library function per `k`, e.g. `zipWith3 f a b c = #zipWith f a b c`.

### index
`index t i j` is the element at row `i`, column `j`. Indices start at 0. A rank-0 tensor takes no index.
- Each index is checked: `0 <= i < size`. Otherwise the program stops through `funcy_rt_error` with a message that contains the shape.
- HIR has no source positions, so the message cannot contain the location that FR-15 asks for.

### fold_rows and fold_cols
```
(fold_rows f z t)[i] = fold f z (row i of t)          -- one value per row
(fold_cols f z t)[j] = fold f z (column j of t)       -- one value per column
```
`t` has rank 2. `f` and `z` follow the same rules as in `fold`. Example: `fold_rows plus 0 [[1, 2], [3, 4]]` is `[3, 7]` and `fold_cols plus 0` gives `[4, 6]`.

### outer
`(outer u v)[i, j] = u[i] * v[j]`. Both operands have rank 1 and the same numeric element type; their lengths may differ.

### iota
`(iota s)[k] = s + k`. Rank 1. `iota @[5]` in FR-07 starts at 0, so the frontend emits `iota 0`. Integers wrap around.

### generate
`(generate f)[i] = f i` for rank 1, and `(generate f)[i, j] = f i j` for rank 2. Rank 0 is not allowed; use `fill`.

### emap
`(emap f t)[i] = f i t[i]` for rank 1, and `(emap f t)[i, j] = f i j t[i, j]` for rank 2. The indices come **before** the element.

### print
`print w x` writes `x` to standard output and returns the world token, which fixes the order as for `putchar`. It writes no newline.

| type | format | example |
| ---- | ------ | ------- |
| `i32`, `i64` | decimal | `-42` |
| `f32`, `f64` | `%g` of C | `0.5`, `1e+10` |
| `i1` | `true` or `false` | `true` |
| `i8` | the character itself | `a` |
| rank 0 | like a scalar | `7` |
| rank 1 | brackets | `[1, 2, 3]` |
| rank 2 | nested brackets, on one line | `[[1, 2], [3, 4]]` |

A string is a list of characters, and lists are not known to the backend. The library prints them with `putchar`.

The lowering puts a scalar into a rank-0 tensor first, so there is one runtime function:
```c
void funcy_rt_print(const void *data, int32_t kind, int32_t rank, const int64_t *sizes);
```
`kind` is the element type: 0 `i1`, 1 `i8`, 2 `i32`, 3 `i64`, 4 `f32`, 5 `f64`. `sizes` has `rank` entries.

### Example in HIR
`generate @[3, 3] (\(r, c) -> ...)`, where the lambda became the function `eye` with two `i32` parameters:
```json
{
  "expr": "app",
  "type": { "name": "tensor", "shape": [3, 3], "datatype": { "name": "f32" } },
  "func": {
    "expr": "blt",
    "name": "generate",
    "type": {
      "name": "function",
      "args": [{ "name": "function", "args": [{ "name": "i32" }, { "name": "i32" }], "ret": { "name": "f32" } }],
      "ret": { "name": "tensor", "shape": [3, 3], "datatype": { "name": "f32" } }
    }
  },
  "args": [{
    "expr": "func",
    "name": "eye",
    "type": { "name": "function", "args": [{ "name": "i32" }, { "name": "i32" }], "ret": { "name": "f32" } }
  }]
}
```

## What the frontend emits
| source | HIR |
| ------ | --- |
| `a + b`, `a - b`, `a ./ b`, `a .< b` on tensors | `add`, `sub`, `div`, `lt`, … |
| `a .* b` | `hadamard` |
| `a * b` on tensors | `matmul` |
| `t .* 0.5`, `t + 1.0` (tensor with scalar) | the element-wise builtin with `fill` of the scalar |
| `t ! (i, j)` | `index t i j` |
| `\(i, j) x -> …` in `emap`, `\(i, j) -> …` in `generate` | a function with separate `i32` parameters; HIR has no tuples |
| `contract` over one axis pair | `matmul`, after a `transpose` if needed |
| `contract` over both axis pairs of two matrices | `fold plus 0 (hadamard a b)` |
| `contract` without axis pairs, on vectors | `outer` |

## IO
| name | arity | HIR type of the use | funcy op | lowering | notes |
| ---- | ----- | ------------------- | -------- | ------------------ | ----- |
| `putchar` | 2 | `(world, i8) -> world` | `funcy.putchar` | runtime call | ordered by the world token |

## Function arguments
`map`, `fold`, `zipWith`, `fold_rows`, `fold_cols`, `generate` and `emap` take a function value. In MLIR every function value has the type `!funcy.closure<sig>`. Any HIR expression of `function` type may be passed:
- a *func* reference: `map square t` gives `funcy.closure_create @square()`;
- a partial application: `map (scale k) t` gives `funcy.closure_create @scale(%k)`;
- a *loc* or *caf* of function type.

A builtin **cannot** be passed as a value, because *blt* only appears as a saturated callee. The frontend eta-expands it into a function, e.g. `fold (+) 0.0 t` becomes `fold plus 0.0 t` with `plus x y = add x y`.

## Later, or not planned
| name | status | reason |
| ---- | ------ | ------ |
| `slice` with strides | later | one offset **and** one stride per dimension, recognised by the number of arguments |
| `concat_rows`, `concat_cols` | later | join two matrices along dimension 0 or 1 |
| `pad_edge`, `index_clamp`, `iterate` | proposed | for iterative solvers on a grid, such as a fluid simulation |
| `conv1d`, `conv2d`, `scan`, `exp`, `log`, `sqrt`, `tanh` | optional | only if a benchmark needs them |
| `contract`, `permute` | not planned | need axis lists, which HIR cannot pass to a builtin; at rank 2 the builtins above cover them |
| `map` with a function that returns a tensor | not planned | needs tensors of tensors; use `fold_rows` or `generate` |

## Example
[`backend/examples/hir/ex5.hir`](../../backend/examples/hir/ex5.hir) (scalars) and [`ex6.hir`](../../backend/examples/hir/ex6.hir) (tensors) use every implemented builtin except `putchar`, which is used in `ex4.hir`. For example, `total z t = fold plus z t` imports to:
```mlir
func.func @total(%arg0: f32, %arg1: tensor<2x3xf32>) -> f32 {
  %0 = funcy.closure_create @plus() : () -> !funcy.closure<(f32, f32) -> f32>
  %1 = funcy.fold %0, %arg0, %arg1 : (!funcy.closure<(f32, f32) -> f32>, f32, tensor<2x3xf32>) -> f32
  return %1 : f32
}
```
The checks live in `backend/tests/import/ex5.test` and `ex6.test`.

## Adding a builtin
1. Specify it in this file: type, meaning, edge cases.
2. Add the funcy op to `backend/include/funcy/dialects/funcy/funcyOps.td`, with a verifier that checks the types given here. Use `funcyUnaryOp` / `funcyBinOp` where possible.
3. Add one row to `backend/include/funcy/conversions/hirToFuncyBltMap.h`:
   - `HIR_BLT_UNARY(name, Op)` or `HIR_BLT_BINARY(name, Op)` when the op needs only its operands and the result type;
   - `HIR_BLT_CUSTOM(name, Handler)` plus `HirImporter::hirBlt_Handler` in `hirToFuncy.cpp` otherwise.
4. Add a pattern to `backend/lib/conversions/funcyToStd.cpp`, and the op to the illegal ops of the pass. `print` is lowered in `funcyToRuntime.cpp` instead, next to `putchar`.
5. Add tests: FileCheck for import and lowering, and a program that **runs** and compares values (the `exec` group of `test.sh`).
6. Change the status in this file to *implemented*.
