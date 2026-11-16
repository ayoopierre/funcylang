# Program
A program consists of a set of functions and a set of CAFs (Constant Applicative Form) which are argument-less functions and are basically lazy global constants.
```json
{
	"funcs": [...],
	"cafs": [...]
}
```
# Functions
Every function has a name, a list of arguments (local bindings) and a single expression as the body.
```json
{
	"name": "...",
	"args": [...],
	"body": {...}
}
```
# Local bindings
Local binding are local variable names represented by an integer unique to the whole program (to not worry about variable name shadowing) along with a usage specifier and type. They appear as function arguments and variables bound by *let* and *match* expressions.
The possible usage specifiers and their meaning are as follows:

| specifier | name   | meaning                                                                |
| --------- | ------ | ---------------------------------------------------------------------- |
| "0"       | unused | this variable is never used                                            |
| "?"       | maybe  | this variable is used zero or one time (depending on execution path)   |
| "1"       | once   | this variable is used exactly once                                     |
| "S"       | strict | this variable is used one or more times (depending on execution path)  |
| "L"       | lazy   | this variable is used zero or more times (depending on execution path) |

The possible type specifiers and their meaning are as follows (scalar types are re-used in MLIR compatible manner):
| mnemonic | name | type |
| -------- | ---- | ---- |
| "any" | Any type | Type representing any. Builtins cannot be any-typed, therefore type of any-typed CAF or function may be infered looking at types of internal expressions. Eg. `{ "name": "any" }` |
| "i32", "i64" | Integer type | Type representing a scalar integer value, eg. `{ "name" : "i32" }` |
| "f32", "f64" | Floating point type | Type representing a scalar floating point value, eg. `{ "name" : "f32" }` |
| "i8" | Character type | Type representing a character, eg `{ name : "i8" }` |
| "tensor" | Tensor type | Type representing a tensor, holds information about shape and underlying datatype, eg. `{ "name" : "tensor", "shape" : [dim1, ...], "datatype" : "f32" }` |
| "function" | Function type | Since builtin function have to be fully saturated, and we have builtin like `map` which takes a callable as parameter, and type inference propagates from bottom up, we need to specify function type. It should provide argument list and return type, eg. `{ "name": "function", "args": [{...}, ...]}, "ret": {...}}` |
```json
{
	"loc": n,
	"usage": "X",
	"type" : {
		"name" : "tensor",
		"shape" : [2, 2],
		"datatype" : "i32"
	}
}
```
# CAFs
A CAF is defined the same as a function except that it has no arguments. It might be also necessary to emit two symbols for each CAF during compilation: one for the location in static memory and one for the function calculating its value in order for the CAF to work as a static thunk.
```json
{
	"name": "...",
	"body": {...}
}
```
# Expressions
Expressions form the bodies of functions and CAFs and might be also nested inside other expressions. Each expression is represented by a JSON object of the form:
```json
{
	"expr": "...",
	...
}
```
## *func*
A reference to a global function with the given name.
```json
{
	"expr": "func",
	"name": "..."
}
```
## *caf*
A reference to a CAF with the given name.
```json
{
	"expr": "caf",
	"name": "..."
}
```
## *blt*
A reference to a compiler built-in function with the given name. Can only appear as the left side of an *app* expression with the number of arguments matching its arity.
```json
{
	"expr": "blt",
	"name": "..."
}
```
## *loc*
A reference to a previously bound local variable.
```json
{
	"expr": "loc",
	"loc": n
}
```
## *app*
This expression represents a call to the function "func" with the arguments given in "args". Note that the expression "func" might be a *func*, *caf*, *blt*, *loc* or *pack*. **The number of arguments in "args" might not match the arity of the *fun* expression** or might not be known (for *caf* and *loc*).
```json
{
	"expr": "app",
	"func": {...},
	"args": [...],
}
```
## *let*
Calculates the value of the expression "bind" and binds it to the local binding "loc" then returns the value of "body" in which the local variable might appear as a *loc* expression.
```json
{
	"expr": "let",
	"loc": {"loc": n, "usage": "X", "type": {...}},
	"bind": {...},
	"body": {...}
}
```
## *if*
```json
{
	"expr": "if",
	"cond": {...},
	"then": {...},
	"else": {...}
}
```
## *match*
Evaluates the expression "scrutinee" which must return a *pack* value. It then checks the tag against the list of "alts" and unpacks the values previously packed and binds them to the local variables in "binds". The number of unpacked values and binds must be the same. It then evaluates the expression "body" in which the bound values might appear as *loc* expressions.
```json
{
	"expr": "match",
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
## *pack*
Can only appear as the left side of an *app* expression with the number of arguments matching its "arity" or on its own if "arity" is 0. When applied to **k** values, constructs a new value containing the tag **t** and all the values it's been applied to.
```json
{
	"expr": "pack",
	"tag": t,
	"arity": k,
}
```
## *int*
Literal expression, returns an integer value.
```json
{
	"expr": "int",
	"val": n,
}
```
## *char*
Literal expression, returns a character value.
```json
{
	"expr": "char",
	"val": "x"
}
```
## *true*
Literal expression, returns the boolean value "true".
```json
{
	"expr": "true"
}
```
## *false*
Literal expression, returns the boolean value "false".
```json
{
	"expr": "false"
}
```
## *unit*
Literal expression, returns the unit value.
```json
{
	"expr": "unit"
}
```
## *world*
Literal expression, returns the value "world". Normally only appears once in the function `_lang_start` applied to the CAF `main`. (a world value will never be read in a correct program so it might as well be implemented as a null pointer)
```json
{
	"expr": "world"
}
```
## *error*
Ends the execution of the program (with a failure exit code) when evaluated.
```json
{
	"expr": "error"
}
```
# Example
Example of a function that adds two integers using the compiler builtin `intadd`.
```json
{
    "funcs": [
        {
            "name": "add",
            "args": [
	            {"loc": 0, "usage": "1", "type" : { "name" : "int" }},
	            {"loc": 1, "usage": "1", "type" : { "name" : "int" }}
	        ],
            "body": {
                "expr": "app",
                "func": {
                    "expr": "blt",
                    "name": "intadd"
                },
                "args": [
                    {
                        "expr": "loc",
                        "loc": 0
                    },
                    {
                        "expr": "loc",
                        "loc": 1
                    }
                ]
            }
        }
    ]
}
```
# Future additions
Expressions (and possibly DAG subexpressions) concerning tensors will be added later after discussions.