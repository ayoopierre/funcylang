# Document Stage 2: System Architecture and Technical Design (Architecture & Technical Design)

---

## 1. System Architecture and Design

### 1.1 Frontend

The compiler frontend is responsible for processing the source program and preparing it for execution by the backend. Its main responsibilities include parsing the source code, performing type checking (including tensor shape validation), applying optimizations and transformations specific to functional programming languages, and generating an intermediate representation (IR) to be consumed by the backend.

The frontend consists of three main stages: parsing, type checking and optimization.

#### Parsing

The parser transforms the input source code into an Abstract Syntax Tree (AST), which represents the syntactic structure of the program.

During this stage, syntax errors are detected and reported to the user. The resulting AST serves as the input to the type-checking stage.

#### Type Checking

The type-checking stage is responsible for validating the semantic correctness of the program and transforming the AST into an intermediate representation suitable for further processing.

This stage consists of several steps:

1. **AST to Typed Intermediate Representation (TIR):** Transforming the AST into a TIR, checking the existence of referenced identifiers and assigning unique internal IDs to identifiers. This allows subsequent stages to distinguish between different declarations, even when they share the same name.

2. **Kind checking:** Validating type expressions and checking the correctness of type-class declarations, type declarations and datatype definitions.

3. **Type checking:** Checking function bodies, inferring types where necessary and validating explicitly declared types. This also includes checking tensor shapes to ensure that tensor operations are applied to compatible dimensions.

4. **Dictionary passing transformation:** Transforming calls to functions associated with type classes into ordinary function calls using the dictionary-passing approach. Type-class constraints are represented explicitly through dictionaries containing the corresponding implementations of class methods.

5. **Type erasure:** Transforming the TIR into a type-stripped intermediate representation (IR). Type information that is no longer required by subsequent compilation stages is removed, producing a simpler representation for optimization.

Both kind checking and type checking use algorithms based on the Hindley–Milner type system with additional support for tensor types.

#### Optimizations

The optimization stage operates on the type-stripped IR and applies transformations intended to improve the resulting program and prepare it for the backend.

The implemented optimizations and program transformations include:

- **Lambda lifting:** Transforming nested function and lambda definitions into top-level functions. Variables captured from the surrounding scope are passed explicitly as additional function arguments.

- **Usage and strictness analysis:** Analyzing how expressions and function arguments are used, including whether their evaluation is required. The results can be used by subsequent transformations to make more informed optimization decisions.

- **Function inlining:** Replacing function calls with the corresponding function bodies, potentially eliminating call overhead and exposing additional optimization opportunities.

- **Dead code elimination:** Removing expressions and definitions that do not contribute to the program's observable behavior.

After all transformations have been applied, the resulting IR is serialized into JSON format and emitted for consumption by the backend.

### 1.2 Backend


---

## 2. Justification of Technology Stack Choice

| Module / Component | Selected Technology | Considered Alternatives                   | Justification and Trade-offs                                        |
| ------------------ | ------------------- | ----------------------------------------- | ------------------------------------------------------------------- |
| **Parser**         | **lalrpop**         | Manual implementation (recursive descent) | Ease of implementation and maintenance, possibly higher performance |

---

## 3. IR Contract

specified in `ir-design.md`

---

**Supervisor Signature (Architecture Acceptance):** ............................................ **Date:** 05.11.2026