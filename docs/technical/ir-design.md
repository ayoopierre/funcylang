# Types
Every type is a JSON object whose `"name"` field holds its mnemonic. Scalar types reuse the MLIR builtin types.

The frontend type checks the program before emitting it. Type annotations in the IR are the results of that type checking. **The backend performs no type inference or checking. It trusts the annotations** and uses them to pick ops and their result types during HIR to MLIR translation.

| mnemonic | name | MLIR mapping | description |
| -------- | ---- | ------------ | ----------- |
| "i1" | Boolean type | `i1` | Type of boolean values, eg. `{ "name": "i1" }` |
| "i8" | Character type | `i8` | Type representing a character, eg. `{ "name": "i8" }` |
| "i32", "i64" | Integer type | `i32`, `i64` | Type representing a scalar integer value, eg. `{ "name": "i32" }` |
| "f32", "f64" | Floating point type | `f32`, `f64` | Type representing a scalar floating point value, eg. `{ "name": "f32" }` |
| "unit" | Unit type | `!funcy.unit` | Type of the unit value, eg. `{ "name": "unit" }` |
| "world" | World type | `!funcy.world` | Type of the world token, eg. `{ "name": "world" }` |
| "tensor" | Tensor type | `tensor<...>` | Type representing a tensor. Holds its shape and the type of its elements (a scalar type object: `i1`, `i8`, `i32`, `i64`, `f32` or `f64`). Every dimension is a non-negative constant, there are no dynamic shapes. A rank-0 tensor has the shape `[]` and holds one element. Elements are ordered row-major (the last index changes fastest), eg. `{ "name": "tensor", "shape": [2, 3], "datatype": { "name": "f32" } }` |
| "function" | Function type | `FunctionType` / `!funcy.closure<...>` | Type of a callable. Builtins must be fully saturated, while builtins like `map` take a callable as an argument, so callables need a type. It gives a flat (non-curried) argument list and the return type, eg. `{ "name": "function", "args": [{...}, ...], "ret": {...} }` |
| "pack" | Packed value type | `!funcy.pack` | Opaque type of every value built by a *pack* expression (a heap cell holding a tag and the packed fields). The IR declares no algebraic data types (see *Packed values*), eg. `{ "name": "pack" }` |
| "any" | Any type | `!funcy.any` | Escape hatch only (see *The any type*) |

## Packed values
The IR has no algebraic data type declarations. Every packed value has the opaque type `pack`. The tag is an attribute of the *pack* expression and of each *match* alternative, and it is not part of the type:
- **Packing:** the field types are the types of the arguments of the *app* that applies the *pack* expression.
- **Unpacking:** the field types are the types of the `binds` of the matching *match* alternative.

The tag is a runtime property of the value and is read by *match*. In general it cannot be known statically, because an `if`, a `match`, a function argument or a list tail can hold values with different tags.

Optionally, when the frontend knows the tag statically, it may add it to the type as a hint, eg. `{ "name": "pack", "tag": 1 }`. The backend may use it to skip the tag check, but correctness must never depend on it.

## The any type
A fully typed program contains no `any`. The frontend should monomorphise polymorphic functions by emitting one specialised copy per instantiation (eg. `map_i32_f32`). `any` remains in the grammar only as a transitional escape hatch. A program that contains it relies on a type inference and specialisation pass on the MLIR side. Builtins cannot be `any`-typed.
# Program
A program consists of a set of functions and a set of CAFs (Constant Applicative Form) which are argument-less functions and are basically lazy global constants.
```json
{
	"funcs": [...],
	"cafs": [...]
}
```
# Functions
Every function has a name, a list of arguments (local bindings), a return type and a single expression as the body. The function signature is `(args[*].type) -> ret`, which maps directly to the `func.func` type. The arity of a function is always the length of `args`. If `ret` is itself a `function` type, the function returns a closure.

**Typing:** `body.type` is equal to `ret`.
```json
{
	"name": "...",
	"args": [...],
	"ret": {...},
	"body": {...}
}
```
# Local bindings
Local bindings are local variable names represented by an integer unique to the whole program (to not worry about variable name shadowing) along with a usage specifier and type. They appear as function arguments and variables bound by *let* and *match* expressions.
The possible usage specifiers and their meaning are as follows:

| specifier | name   | meaning                                                                |
| --------- | ------ | ---------------------------------------------------------------------- |
| "0"       | unused | this variable is never used                                            |
| "?"       | maybe  | this variable is used zero or one time (depending on execution path)   |
| "1"       | once   | this variable is used exactly once                                     |
| "S"       | strict | this variable is used one or more times (depending on execution path)  |
| "L"       | lazy   | this variable is used zero or more times (depending on execution path) |

```json
{
	"loc": n,
	"usage": "X",
	"type": {
		"name": "tensor",
		"shape": [2, 2],
		"datatype": { "name": "i32" }
	}
}
```
# CAFs
A CAF is defined the same as a function except that it has no arguments, and it declares the type of its value instead of a return type. A CAF may be function-typed (eg. a point-free definition `inc = add 1`), in which case referencing it yields a closure. It might be also necessary to emit two symbols for each CAF during compilation: one for the location in static memory and one for the function calculating its value in order for the CAF to work as a static thunk.

**Typing:** `body.type` is equal to `type`.
```json
{
	"name": "...",
	"type": {...},
	"body": {...}
}
```
# Expressions
Expressions form the bodies of functions and CAFs and might be also nested inside other expressions. Each expression is represented by a JSON object of the form:
```json
{
	"expr": "...",
	"type": {...},
	...
}
```
**Every expression carries a `"type"` field: the type of the value it evaluates to.** The only exceptions are literals (*i32*, *i64*, *f32*, *f64*, *char*, *true*, *false*, *unit*, *world*), which have a single possible type and so carry no `"type"` field, and *error*, whose `"type"` is optional. A *tensor* literal does carry a `"type"`, because its values alone do not determine the shape and the element type. Each expression becomes one or more MLIR ops, and the type of the resulting value is read directly from this field. Some annotations are redundant (eg. a *loc* has the same type as its binding). They are kept on purpose so that the translation of a node never needs to look anything up.

Every expression (including literals) may also carry an optional `"src"` field: its position in the funcylang source, with `line` and `col` counted from 1. It becomes the MLIR location of the ops emitted for the expression and is used in diagnostics. Without it, the location is just the name of the HIR file.
```json
"src": { "path": "prog.fl", "line": 3, "col": 9 }
```
## *func*
A reference to a global function with the given name.

**Typing:** a `function` type equal to the signature of the referenced function. **Lowering:** a symbol reference. When used on its own (not as the left side of an *app*), it becomes `funcy.closure_create @name()` with no captures.
```json
{
	"expr": "func",
	"type": { "name": "function", "args": [...], "ret": {...} },
	"name": "..."
}
```
## *caf*
A reference to a CAF with the given name.

**Typing:** the declared `type` of the CAF. **Lowering:** loads (and forces) the CAF's thunk.
```json
{
	"expr": "caf",
	"type": {...},
	"name": "..."
}
```
## *blt*
A reference to a compiler built-in function with the given name. Can only appear as the left side of an *app* expression with the number of arguments matching its arity.

**Typing:** the `function` type of **this particular use** of the builtin, eg. `add` on integers has `{ "name": "function", "args": [i32, i32], "ret": i32 }`. This selects the op and resolves overloaded builtins (eg. `add` on scalars versus tensors). The builtin names are listed in [`builtins.md`](builtins.md).
```json
{
	"expr": "blt",
	"type": { "name": "function", "args": [...], "ret": {...} },
	"name": "..."
}
```
## *loc*
A reference to a previously bound local variable.

**Typing:** the type of its binding. **Lowering:** the SSA value bound to the variable.
```json
{
	"expr": "loc",
	"type": {...},
	"loc": n
}
```
## *app*
This expression represents a call to the function "func" with the arguments given in "args". Note that the expression "func" might be a *func*, *caf*, *blt*, *loc* or *pack*. **The number of arguments in "args" might not match the arity of the "func" expression**.

**Typing:** let `func.type` be `{ "name": "function", "args": [A1, ..., An], "ret": R }` and let `m` be the length of `args`. Then `args[i].type` is `Ai`, and:

| case | `type` | lowering |
| ---- | ------ | -------- |
| `m == n` (saturated) | `R` | `func.call` for *func*, the builtin op for *blt*, `funcy.pack` for *pack*, `funcy.closure_app` for *caf* and *loc* |
| `m < n` (partial) | `{ "name": "function", "args": [A(m+1), ..., An], "ret": R }` | `funcy.closure_create`, result `!funcy.closure<(A(m+1), ..., An) -> R>` (or `funcy.closure_app` returning a closure when "func" is already a closure) |
| `m > n` (oversaturated) | not allowed | the frontend emits nested *app* expressions instead: a saturated *app* whose result (of `function` type) is applied to the remaining arguments |

*blt* and *pack* must always be saturated (`m == n`).
```json
{
	"expr": "app",
	"type": {...},
	"func": {...},
	"args": [...]
}
```
## *let*
Calculates the value of the expression "bind" and binds it to the local binding "loc" then returns the value of "body" in which the local variable might appear as a *loc* expression.

**Typing:** `type` is equal to `body.type`, and `loc.type` is equal to `bind.type`.
```json
{
	"expr": "let",
	"type": {...},
	"loc": {"loc": n, "usage": "X", "type": {...}},
	"bind": {...},
	"body": {...}
}
```
## *if*
**Typing:** `cond.type` is `i1`. `type` is the type of the whole expression and is authoritative (see *Branch types*). **Lowering:** `scf.if` with result type `type`.
```json
{
	"expr": "if",
	"type": {...},
	"cond": {...},
	"then": {...},
	"else": {...}
}
```
## *match*
Evaluates the expression "scrutinee" which must return a *pack* value. It then checks the tag against the list of "alts" and unpacks the values previously packed and binds them to the local variables in "binds". The number of unpacked values and binds must be the same. It then evaluates the expression "body" in which the bound values might appear as *loc* expressions.

**Typing:** `scrutinee.type` is `pack`. `type` is the type of the whole expression and is authoritative (see *Branch types*). The types of `binds` give the types (and so the layout) of the unpacked fields. **Lowering:** a switch on the runtime tag, then each alternative unpacks its fields using its `binds` types.
```json
{
	"expr": "match",
	"type": {...},
	"scrutinee": {...},
	"alts": [
		{
			"tag": t,
			"binds": [{"loc": n, "usage": "X", "type": {...}}, ...],
			"body": {...}
		},
		...
	]
}
```
## Branch types
The branches of an *if* (`then`, `else`) and of a *match* (`alts[i].body`) may have types that differ from each other. The type of the *if* / *match* node itself is the result type, and each branch is brought to it while lowering:
- equal to `type`: used as it is.
- *error* without a type (or with type `any`): lowered as `funcy.error` with result type `type`. This is the common case, eg. `if c then 1 else error`.
- `pack` with a different static tag hint (eg. `{ "name": "pack", "tag": 0 }` and `{ "name": "pack", "tag": 1 }`): the hint is dropped, the result is a plain `pack`.
- `any`: converted with `funcy.cast` to `type`.

Any other mismatch means the frontend emitted an ill-typed program.
## *pack*
Can only appear as the left side of an *app* expression with the number of arguments matching its "arity" or on its own if "arity" is 0. When applied to **k** values, constructs a new value containing the tag **t** and all the values it's been applied to.

**Typing:** if "arity" is 0, `{ "name": "pack" }`. Otherwise a `function` type that takes the **k** field types and returns `{ "name": "pack" }`. **Lowering:** `funcy.pack` with the tag as an attribute.
```json
{
	"expr": "pack",
	"type": {...},
	"tag": t,
	"arity": k
}
```
## *i32*
Literal expression, returns an integer value.

**Typing:** always `i32` (no `"type"` field). **Lowering:** `funcy.const_i32`.
```json
{
	"expr": "i32",
	"val": n
}
```
## *i64*
Literal expression, returns an integer value.

**Typing:** always `i64` (no `"type"` field). **Lowering:** `funcy.const_i64`.
```json
{
	"expr": "i64",
	"val": n
}
```
## *f32*
Literal expression, returns a floating point value.

**Typing:** always `f32` (no `"type"` field). **Lowering:** `funcy.const_f32`.
```json
{
	"expr": "f32",
	"val": n
}
```
## *f64*
Literal expression, returns a floating point value.

**Typing:** always `f64` (no `"type"` field). **Lowering:** `funcy.const_f64`.
```json
{
	"expr": "f64",
	"val": n
}
```
## *char*
Literal expression, returns a character value.

**Typing:** always `i8` (no `"type"` field). **Lowering:** `funcy.const_i8`.
```json
{
	"expr": "char",
	"val": "x"
}
```
## *true*
Literal expression, returns the boolean value "true".

**Typing:** always `i1` (no `"type"` field). **Lowering:** `funcy.const_bool`.
```json
{
	"expr": "true"
}
```
## *false*
Literal expression, returns the boolean value "false".

**Typing:** always `i1` (no `"type"` field). **Lowering:** `funcy.const_bool`.
```json
{
	"expr": "false"
}
```
## *unit*
Literal expression, returns the unit value.

**Typing:** always `unit` (no `"type"` field). **Lowering:** `funcy.unit`.
```json
{
	"expr": "unit"
}
```
## *world*
Literal expression, returns the value "world". Normally only appears once in the function `_lang_start` applied to the CAF `main`. (a world value will never be read in a correct program so it might as well be implemented as a null pointer)

**Typing:** always `world` (no `"type"` field). **Lowering:** `funcy.world`.
```json
{
	"expr": "world"
}
```
## *error*
Ends the execution of the program (with a failure exit code) when evaluated.

**Typing:** optional. Without a `"type"` field it is `any`, meaning it takes the type its context expects (eg. the type of the *if* it is a branch of, see *Branch types*). **Lowering:** `funcy.error` with that result type.
```json
{
	"expr": "error"
}
```
## *tensor*
Literal expression, returns a tensor whose elements are all constants.

`vals` is a flat list with one value per element, in row-major order. It is not nested: the shape is given only by the type. The example is the matrix `[[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]]`. A rank-0 tensor (`"shape": []`) has exactly one value.

The values depend on the element type:

| element type | value |
| ------------ | ----- |
| `i1` | `true` or `false` |
| `i8` | character code, an integer from 0 to 255 |
| `i32`, `i64` | integer that fits the type |
| `f32`, `f64` | number (`f32` is rounded to the nearest representable value) |

**Typing:** `type` is the `tensor` type of the literal. The number of values must equal the product of the dimensions; the backend checks this. **Lowering:** `arith.constant dense<...>`.
```json
{
	"expr": "tensor",
	"type": { "name": "tensor", "shape": [2, 3], "datatype": { "name": "f32" } },
	"vals": [1.0, 2.0, 3.0, 4.0, 5.0, 6.0]
}
```
# Typing invariants
The frontend guarantees the following. The backend does not check them again:
- Every expression except scalar literals (including *unit* and *world*) and *error* has a `"type"`. Apart from untyped *error*, a fully typed program contains no `any`.
- Function: `body.type == ret`. CAF: `body.type == type`.
- *loc*: `type` is the type of its binding. *func* / *caf*: `type` is the signature / declared type of the referenced symbol.
- *app*: as given in the *app* section. There is no oversaturation. *blt* and *pack* are always saturated.
- *let*: `loc.type == bind.type` and `type == body.type`.
- *if*: `cond.type` is `i1`, and every branch can be brought to `type` (see *Branch types*).
- *match*: `scrutinee.type` is `pack`, and every alternative can be brought to `type` (see *Branch types*).
- For a given tag, the field types used when packing match the `binds` types used when unpacking.
# Examples
## Adding two integers
A function that adds two integers using the compiler builtin `add`.
```json
{
    "funcs": [
        {
            "name": "add",
            "args": [
                {"loc": 0, "usage": "1", "type": { "name": "i32" }},
                {"loc": 1, "usage": "1", "type": { "name": "i32" }}
            ],
            "ret": { "name": "i32" },
            "body": {
                "expr": "app",
                "type": { "name": "i32" },
                "func": {
                    "expr": "blt",
                    "type": {
                        "name": "function",
                        "args": [{ "name": "i32" }, { "name": "i32" }],
                        "ret": { "name": "i32" }
                    },
                    "name": "add"
                },
                "args": [
                    { "expr": "loc", "type": { "name": "i32" }, "loc": 0 },
                    { "expr": "loc", "type": { "name": "i32" }, "loc": 1 }
                ]
            }
        }
    ],
    "cafs": []
}
```
## Partial application and packed values
Here `inc = add 1` is a function-typed CAF built by partial application, so it lowers to `funcy.closure_create`. `singleton x = Cons x Nil` packs a list cell (tag 0 is `Nil` with no fields, and tag 1 is `Cons` with fields `i32` and `pack`). `head xs` unpacks it again, using its `binds` for the field types. Its `Nil` branch is an untyped *error*, which takes the `i32` type of the *match*. The `add` function from the previous example is omitted.
```json
{
    "funcs": [
        {
            "name": "singleton",
            "args": [{"loc": 2, "usage": "1", "type": { "name": "i32" }}],
            "ret": { "name": "pack" },
            "body": {
                "expr": "app",
                "type": { "name": "pack" },
                "func": {
                    "expr": "pack",
                    "type": {
                        "name": "function",
                        "args": [{ "name": "i32" }, { "name": "pack" }],
                        "ret": { "name": "pack" }
                    },
                    "tag": 1,
                    "arity": 2
                },
                "args": [
                    { "expr": "loc", "type": { "name": "i32" }, "loc": 2 },
                    { "expr": "pack", "type": { "name": "pack" }, "tag": 0, "arity": 0 }
                ]
            }
        },
        {
            "name": "head",
            "args": [{"loc": 3, "usage": "1", "type": { "name": "pack" }}],
            "ret": { "name": "i32" },
            "body": {
                "expr": "match",
                "type": { "name": "i32" },
                "scrutinee": { "expr": "loc", "type": { "name": "pack" }, "loc": 3 },
                "alts": [
                    {
                        "tag": 0,
                        "binds": [],
                        "body": { "expr": "error" }
                    },
                    {
                        "tag": 1,
                        "binds": [
                            {"loc": 4, "usage": "1", "type": { "name": "i32" }},
                            {"loc": 5, "usage": "0", "type": { "name": "pack" }}
                        ],
                        "body": { "expr": "loc", "type": { "name": "i32" }, "loc": 4 }
                    }
                ]
            }
        }
    ],
    "cafs": [
        {
            "name": "inc",
            "type": {
                "name": "function",
                "args": [{ "name": "i32" }],
                "ret": { "name": "i32" }
            },
            "body": {
                "expr": "app",
                "type": {
                    "name": "function",
                    "args": [{ "name": "i32" }],
                    "ret": { "name": "i32" }
                },
                "func": {
                    "expr": "func",
                    "type": {
                        "name": "function",
                        "args": [{ "name": "i32" }, { "name": "i32" }],
                        "ret": { "name": "i32" }
                    },
                    "name": "add"
                },
                "args": [
                    { "expr": "i32", "val": 1 }
                ]
            }
        }
    ]
}
```
More complete programs are in `backend/examples/hir`.
# Future additions
A *tensor* literal holds only constants. An expression for a tensor with computed elements, eg. `[x, y + 1.0]`, may be added later. Operations on tensors are builtins, see [`builtins.md`](builtins.md).
