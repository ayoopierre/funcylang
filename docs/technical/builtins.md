# Builtins
Builtins are the operations the compiler provides directly. In HIR a builtin is a *blt* expression (see [`ir-design.md`](ir-design.md#blt)). It always appears as the callee of a saturated *app*. In source code it is written as `#name`.

This file lists the builtin names the backend recognises. An unknown name is rejected by `funcy-import` with `unknown builtin '<name>'`.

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

**Element-wise** builtins applied to tensors work per element. Both operands must have **the same shape and element type**. There is no implicit broadcasting: `a .* 0.5` must be expressed with `map`.

## Scalar and element-wise
| name | arity | HIR type of the use | funcy op | std lowering (planned) | notes |
| ---- | ----- | ------------------- | -------- | ---------------------- | ----- |
| `add` | 2 | `(T, T) -> T`, numeric | `funcy.add` | `arith.addi` / `arith.addf` | integers wrap around |
| `sub` | 2 | `(T, T) -> T`, numeric | `funcy.sub` | `arith.subi` / `arith.subf` | |
| `mul` | 2 | `(n, n) -> n` | `funcy.mul` | `arith.muli` / `arith.mulf` | **scalars only**: use `hadamard` or `matmul` for tensors |
| `div` | 2 | `(T, T) -> T`, numeric | `funcy.div` | `arith.divsi` / `arith.divf` | integer division truncates towards zero (as in C) |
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
| `cast` | 1 | `T -> U`, numeric, same shape | `funcy.cast` | `arith.ext*/trunc*/sitofp/fptosi` | target = result type of the use; float → int truncates towards zero |

A comparison of tensors gives a `tensor<S x i1>` of the same shape. It is element-wise, not a reduction to `i1`. A reduction is written with `fold`.

## Tensor
| name | arity | HIR type of the use | funcy op | std lowering (planned) | notes |
| ---- | ----- | ------------------- | -------- | ---------------------- | ----- |
| `hadamard` | 2 | `(tensor<S x n>, tensor<S x n>) -> tensor<S x n>` | `funcy.hadamard_prod` | `arith.muli` / `arith.mulf` on tensors → `linalg.generic` | element-wise product (`.*`) |
| `matmul` | 2 | `(tensor<A x k x n>, tensor<k x B x n>) -> tensor<A x B x n>` | `funcy.matmul` | `linalg.matmul` / `linalg.dot` / `linalg.generic` | contracts the last axis of the first operand with the first axis of the second (FR-09). Rank 2 × rank 2 is the matrix product; rank 1 × rank 1 is the dot product with a rank-0 result |
| `transpose` | 1 | `tensor<m x n x e> -> tensor<n x m x e>` | `funcy.transpose` | `linalg.transpose [1, 0]` | rank 2 only |
| `reshape` | 1 | `tensor<S x e> -> tensor<S' x e>` | `funcy.reshape` | `tensor.reshape` / `expand_shape` / `collapse_shape` | `S'` comes from the result type; both shapes have the same number of elements; row-major order is kept |
| `cast` | 1 | `tensor<S x n> -> tensor<S x m>` | `funcy.cast` | element-wise `arith` cast | the scalar `cast` applied per element |
| `slice` | 1 + rank | `(tensor<S x e>, i32, …, i32) -> tensor<S' x e>` | `funcy.slice` | `tensor.extract_slice` | one `i32` offset per dimension (runtime values), sizes = `S'` from the result type, stride 1; bounds are checked at runtime |
| `map` | 2 | `((a) -> b, tensor<S x a>) -> tensor<S x b>` | `funcy.map` | `linalg.generic` with the inlined function | applies `f` to every element; `b` must be a scalar |
| `fold` | 3 | `((e, e) -> e, e, tensor<S x e>) -> e` | `funcy.fold` | `linalg.reduce` | `fold f z t`: `f` must be associative and `z` its identity, because elements may be combined in any order (FR-14) |

`sum`, `product`, `minimum`, `maximum`, `any` and `all` are not builtins. They are library functions defined with `fold`.

## IO
| name | arity | HIR type of the use | funcy op | lowering (planned) | notes |
| ---- | ----- | ------------------- | -------- | ------------------ | ----- |
| `putchar` | 2 | `(world, i8) -> world` | `funcy.putchar` | runtime call | ordered by the world token |

## Function arguments
`map` and `fold` take a function value. In MLIR every function value has the type `!funcy.closure<sig>`. Any HIR expression of `function` type may be passed:
- a *func* reference: `map square t` gives `funcy.closure_create @square()`;
- a partial application: `map (scale k) t` gives `funcy.closure_create @scale(%k)`;
- a *loc* or *caf* of function type.

A builtin **cannot** be passed as a value, because *blt* only appears as a saturated callee. The frontend eta-expands it into a function, e.g. `fold (+) 0.0 t` becomes `fold plus 0.0 t` with `plus x y = add x y`.

## Not builtins yet
| name | reason |
| ---- | ------ |
| `zipWith`, `emap`, `generate` | need a multi-argument or index-taking element function; to be added after `map` lowers |
| `fill`, `zeros`, `ones`, `iota` | need a shape argument; the shape could come from the result type, so they can be added in the same way as `reshape` |
| `contract`, `permute` | need axis lists, which HIR cannot pass to a builtin (no compile-time arguments) |
| `!` (element access) | to be added as `index t i0 … in-1`, in the same way as `slice` |
| `print` | needs runtime formatting support; only `putchar` exists |
| float literals | not a builtin, but HIR has no float literal yet; float constants must currently come from function arguments |

## Example
[`backend/examples/hir/ex5.hir`](../../backend/examples/hir/ex5.hir) (scalars) and [`ex6.hir`](../../backend/examples/hir/ex6.hir) (tensors) use every builtin above except `putchar`, which is used in `ex4.hir`. For example, `total z t = fold plus z t` imports to:
```mlir
func.func @total(%arg0: f32, %arg1: tensor<2x3xf32>) -> f32 {
  %0 = funcy.closure_create @plus() : () -> !funcy.closure<(f32, f32) -> f32>
  %1 = funcy.fold %0, %arg0, %arg1 : (!funcy.closure<(f32, f32) -> f32>, f32, tensor<2x3xf32>) -> f32
  return %1 : f32
}
```
The checks live in `backend/tests/import/ex5.test` and `ex6.test`.

## Adding a builtin
1. Add a row to the table in this file.
2. Add the funcy op to `backend/include/funcy/dialects/funcy/funcyOps.td` (use `funcyUnaryOp` / `funcyBinOp` where possible, plus a verifier when the result type is constrained).
3. Add one row to `backend/include/funcy/conversions/hirToFuncyBltMap.h`:
   - `HIR_BLT_UNARY(name, Op)` or `HIR_BLT_BINARY(name, Op)` when the op needs only its operands and the result type;
   - `HIR_BLT_CUSTOM(name, Handler)` plus `HirImporter::hirBlt_Handler` in `hirToFuncy.cpp` otherwise.
4. Add the builtin to an example and a FileCheck test.
