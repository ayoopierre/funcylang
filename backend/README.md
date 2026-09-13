# funcylang backend

This directory owns lowering the front-end's **Tree IR** to executable CPU or
GPU code.  It is a C++/MLIR project; the front end remains a Rust project and
does not need to link MLIR.

## Build

Use the `MLIR_DIR` from the LLVM build you already made. It is the directory
that contains `MLIRConfig.cmake`, usually `<llvm-build>/lib/cmake/mlir`.

```bash
cmake --preset dev -DMLIR_DIR=/absolute/path/to/llvm-build/lib/cmake/mlir
cmake --build build
./build/backend/funcy-compile examples/add.json --emit=mlir
```

`LLVM_DIR` is usually discovered from `MLIR_DIR`. Set it explicitly if your
LLVM installation places the two package files separately.

## Boundary with Rust

`include/funcy/backend/TreeIR.h` is the stable semantic boundary.  For the
first milestone the Rust front end emits JSON matching `examples/add.json` and
invokes `funcy-compile`. JSON is intentionally only a transport format: the
in-memory `Program`/`Node` types define the contract, so switching to a C ABI,
FlatBuffers, or Cap'n Proto later does not affect lowering.

The initial node set is small (`argument`, `constant`, `add`, `multiply`). Add
tensor operations by extending `OpCode`, the importer, and `lowerToMLIR` in
one change. Do not expose MLIR operation names to the Rust front end.

`argument` nodes become function parameters in their listed order. Every
other node must refer only to prior nodes, keeping the serialized tree/DAG
topologically ordered and making invalid input cheap to reject.

## Lowering roadmap

```
Tree IR -> func + tensor/linalg/arith -> SCF/affine -> LLVM (CPU)
                                      \-> gpu -> nvvm/rocdl (GPU)
```

The checked-in pipeline currently builds the first MLIR layer and selects a
target. The target-specific lowering functions are explicit extension points;
this avoids committing too early to CUDA versus ROCm or a runtime ABI.

The runtime (`lib/Runtime`) owns device discovery, compilation cache keys,
buffers, and dispatch. Control flow stays in the Rust/front-end runtime; only
pure, DAGable regions enter this backend.
