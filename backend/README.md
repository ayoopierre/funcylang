# funcylang backend
Backend is structured in following manner:
```
backend/
├── CMakeLists.txt
├── examples/
├── include/
│   └── funcy/
│       ├── conversions/
│       ├── dialects/
│       │   └── funcy/
│       ├── hir/
│       ├── pipelines/
│       ├── targets/
│       ├── runtime/
│       └── transforms/
├── lib/
│   ├── conversions/
│   ├── dialects/
│   ├── hir/
│   ├── pipelines/
│   ├── targets/
│   └── transforms/
├── README.md
├── runtime/
├── tests/
└── tools/
```
- `examples` - directory containing example dialect and IR sources.
- `converstions` - implementation of rules for rewriting from one IR to another. Here for instance implementation of `hir` (handoff IR) to MLIR standard IR set is implemented.
- `transforms` - implementation of optimization rewrites is placed here. For instance linalg kernel fusion or similar techniques are suppsoed to be implemented here.
- `pipelines` - implmentation of named pass pipelines. For instance complete `hir` to vectorized LLVM IR or `hir` to GPU gencode (includes optimization).
- `targets` - target options for LLVM IR emission. Basically kernelized DAGs are either dispatched via function call (or direct inline code gen), or LLVM IR calls to CUDA RT is done on approprietly generated kernels.
- `runtime` - define and implement tensor ABI. Provide memory managament, IO and other similar functionalities. Runtime functions are supposed to be called via pure LLVM IR on the host side. Additional functionalities like scheduling, tracing and funcylang-C++ interoperability is supposed to be implemented in this layer as well.

## Structure notes
1. **Every lowering is supposed to be a MLIR pass** - declare a pass in `Passes.td`. The only exception is `hir` lowering, since its input is not a MLIR compatible dialect but AST which acts as handoff IR.
2. **Conversion patterns** - convertsion is gorouped with a MLIR triplet (`RewritePatternSet` + `ConversionTarget` + `TypeConverter`), expose `populateXxxPatterns(...)` for specific conversions.
3. **Pipelines** - pipelines are ordered sequeunce of conversions being applied. The should be named for reuse.
4. **Handling HIR** `hir/Builtins.def` (name, arity, signature, lowering kind) is included by the verifier, type inference and lowering. Adding a builtin = one line + one lowering case + one test.

## Building
### Requirements
Below there are specified required dependencies to build backend:
1. LLVM monorepo build with core LLVM functionalities and MLIR
2. Some test framework <TBD>

### Build
1. Create build directory
2. Run `cmake --preset dev -DMLIR_DIR=/absolute/path/to/llvm-build/lib/cmake/mlir -DCMAKE_EXPORT_COMPILE_COMMANDS=ON ..`
3. Run `cmake --build .`

### LSP
The best way to work with LLVM based codebase is to have good langauge server, for instance `clangd`. For `clangd` language server to work properly we need to point it to the database which stores all refrences during build. Since LLVM codebase is complex and contatins a lot of moving parts, setting include path manually is a headache. Therefore the best way is to instruct Cmake to provide `compile_commands.json` file while building:
1. If project is not configured yet:
    - Create `build/`
    - Go to `\build`
    - Genereate project using main `CMakeLists.txt` - `cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON ..`
2. If project already configured:
    - In `build` - `cmake -B . -DCMAKE_EXPORT_COMPILE_COMMANDS=ON`

Once compile commands are in place, we need to point `clangd` server o the `build/`. Create `.clangd` file and add:
```yaml
CompileFlags:
  CompilationDatabase: build
```
Restart language server.