# About
Generally compilation flow looks more or less like this:

```mermaid
graph TD;
A[Haskell like front end with tensor intrinsics] --Front-end tok/parser--> B
B[HIR represented as JSON] --HIR AST loader--> C
C[C++ backend HIR AST representation] --HIR AST to funcy dialect --> D
D[Program represented in custom funcy dialect in MLIR framework] --MLIR funcy to std conversions--> E
E[Program represented in builtin MLIR dialects] --MLIR lowering and optimization passes--> F;
F[CPU/GPU executable linked against runtime]
```

This document focuses on lowering from HIR JSON representation to custom funcy dialect and introducing program to MLIR framework. We aim to introduce a dialect which maps HIR to MLIR framework and introduce progressive lowerings to strip away functional semantics of HIR and lower to builtin MLIR dialects (mainly `arith`, `linalg`, `func` and `scf`). This document contains architecture and definition of the funcy dialect which acts as a intermediate layer between frontend/HIR and MLIR layer.

## funcy dialect
HIR has limited operation scope and we can represent each HIR AST node as diffrent funcy op and progresivelly strip away functional semantics until we arrive at program represented in builtin dialect set.

1. **Program** - in our case program is represented as bunch of functions and CAFs with entry point at main function. To represent this in MLIR enviroment, we can simply use builtin module which is basically a symbol table.
2. **Functions** - we want this to be represented as `funcy.func @f(%a: !funcy.value {funcy.usage = #funcy.usage<once>}, ...) -> !funcy.value { ... }`. This should provide a function name, signature (arguments and their usage semantics and return type), function level attributes, region containing function body and a terminator which defines how the function exits and returns values.
3. **CAFs** - we want this to be represented as `funcy.caf @c {... funcy.return %v }`. This is a symbol with one region and no arguments that is to be stored in the same top level as functions in the program module. There is slight diffrence on how functions and CAFs are refrenced in code and the fact that due to lack of side-effects CAFs may be materialized once and cached.
4. **`func` refrence** - `%f = funcy.funcRef @f`, this treats a function as a value - for instnace used as a `map` builtin attribute.
5. **`caf` refrence** - `%c = funcy.cafRef @c`. Simply refrence to a CAF value - the question that remains is the laziness. Can be calculated in lazy manner and cached however ideally we would like to analyze usage chain by calls and determine if used (guess sometimes we can strip a CAF because of the DCE). Basically inserts value to the caller.
6. **Function application** - `%r = funcy.app %f(args ...)`. Over/under application is allowed and should create a closure object. Basically we would have semantics where for, for instance, a binary op partial application creates SSA value of closure type that binds part of the arguments. For instance:
```
funcy.func @add(
    %a: !funcy.value,
    %b: !funcy.value
) -> !funcy.value {
    %result = arith.add %a, %b
    funcy.return %result; 
}
```
and application like `%closure = funcy.app @add(%x)` would create representation as:
```
closure {
    callable = @add
    bound_arguments = [%x]
}
```
After that actual closure applicatio would look like `%result = funcy.app %closure(%y)`. Therefore for given scope callable search list would be, the local scope plus global one. Note that closures signature changes when application is done, where arugment list is smaller however return type does not change.
7. **Builtins** - builtins should have direct conversion rules to MLIR builtin dialect operation set. Direct builtin call has limited usage semantics (mainly it cannot be a closure). This should look like `%r = funcy.add %a, %b : (i32, i32) -> i32` (one op per builtin, see [`builtins.md`](builtins.md)).
8. **Pack expression** - [[general-notes#adts---algebraic-data-types|About ADTs]] - Here lowering should be straight forward as again we support here `arity = operadns`. TBD
9. **Let expreession** - [[general-notes#let-expressions|About let expressions]] - and identity op that keeps the usage and marks sharing point. Rather then creating a closure we mark refrence to global symbol that is shared computation between contexts. If materialized skip calculation in the dataflow and provide value.
10. **If expression** - We want syntax like `%r = funcy.if %c {...; funcy.yield %t} else {...; funcy.yield %e}`
11. **Match expression** - TBD
12. **Int, Char** - simply `funcy.int 42` and `funcy.char 23`.
13. **Boolean** - `funcy.bool true/false`
14. **Unit, world and error** - simply `funcy.unit`, `funcy.world` and `funcy.error`, simply ops with no operands.
15. **Usage** - A simple enum attribute for types in funcy dialect that looks like `#funcy.usage<unused/maybe/once/strict/lazy>`.

## Mapping functional IR (HIR) to MLIR SSA imperative flow
1. HIR node int/char/true/... - this is a simple literal which can be emited directly with value.
2. `loc n` - lookup to enviroment if it holds a thunk - sometimes depdendin on usage pattern should force computation (may be expressed via attribute).
3. Function refrence - provide function as value, in this case simply emit a `funcy.funcRef @f` expression to refrence existing function.
4. CAFs - simply a lazily initalized global. Compute on refrence and cache in runtime.
5. Function application on builtin - since this will be always saturated we can always this may always emit actual builtin operation.
6. Generic function application - there are couple things that may happen here. First if we have saturated call we may emit direct call, if under sturated we need to create a closure which should be managed by runtime.

## Passes
### Initial translation
Initial translation should be as direct as possible. Simply map concepts to MLIR.

### Type inference
Only type information provided from HIR is for local bindings. Other functions should should remain anonymous - however since we know that builtins are well saturated and 