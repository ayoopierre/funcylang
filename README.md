# funcylang
funcylang is a small functional language with Haskell-like syntax and built-in tensors. Programs are compiled to native executables. The goal is to describe tensor computations as pure functions and let the compiler optimise them, first for the CPU and later for the GPU.

The compiler has two parts:
- **Frontend** (`frontend/`, Rust): parses and type-checks `.fl` files, and writes the program as HIR, a JSON format described in [`ir-design.md`](docs/technical/ir-design.md).
- **Backend** (`backend/`, C++ and MLIR): translates HIR to our own MLIR dialect (`funcy`), and lowers it through the standard MLIR dialects to LLVM IR. A small C runtime (`backend/runtime/`) provides memory allocation, IO and errors.

**Current state:** scalar programs compile from `.fl` to an executable. Tensors work only in the backend, starting from HIR. Memory is managed by a garbage collector. There is no GPU support yet.

## Requirements
Developed and tested on x86-64 Linux.

| Tool | Version | Needed for |
| :-- | :-- | :-- |
| LLVM and MLIR | commit `da138053e78c5af7b83f49674b4e190e1803102d` (23.0.0git), built from source | backend |
| CMake | 3.28 or newer | backend |
| Ninja | any recent | backend |
| C and C++ compiler | C++17; tested with GCC 15.2 | backend, linking programs |
| Git and internet access | any recent | first configuration of the backend, see below |
| Python 3 | any recent | backend tests |
| Rust and Cargo | recent stable; tested with 1.100.1 | frontend |

### Building LLVM
MLIR changes its C++ interfaces often, so use exactly this commit:
```sh
git clone https://github.com/llvm/llvm-project.git
cd llvm-project
git checkout da138053e78c5af7b83f49674b4e190e1803102d

cmake -G Ninja -S llvm -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DLLVM_ENABLE_PROJECTS=mlir \
    -DLLVM_TARGETS_TO_BUILD="X86;NVPTX;AMDGPU"
cmake --build build
```
- `mlir` is required.
- `X86` is required to generate code. `NVPTX` and `AMDGPU` are for the planned GPU support.
- Build everything (no `--target`): besides the libraries we use `mlir-translate`, `opt`, `llc`, and for the tests `llvm-lit`, `FileCheck` and `not`.
- There is no need to install it; we use the build directory directly.
- Optional: `-DLLVM_ENABLE_ASSERTIONS=ON` enables `--debug-only=...` in `funcy-opt`, which helps when debugging passes.

## Building funcylang
Run all commands from the root of this repository.

**Frontend**, creates `frontend/target/debug/funcyc`:
```sh
cargo build --manifest-path frontend/Cargo.toml
```

**Backend**, creates `build/bin/funcy-import`, `build/bin/funcy-opt` and the runtime libraries in `build/lib/`:
```sh
cmake --preset dev -DMLIR_DIR=/absolute/path/to/llvm-project/build/lib/cmake/mlir
cmake --build build
```
The first `cmake` call downloads the [Boehm garbage collector](https://github.com/ivmai/bdwgc) (v8.2.12) into `build/_deps/`. It is built with the runtime, so it does not have to be installed.

The `dev` preset is a debug build. `--preset release` builds an optimised compiler in `build-release/`.

## Compiling a program
There are two steps: the frontend writes HIR, and `funcyc.sh` turns it into an executable.
```sh
frontend/target/debug/funcyc frontend/examples/fact.fl > /tmp/fact.hir
./funcyc.sh /tmp/fact.hir -o /tmp/fact --run      # prints 120
```
`funcyc.sh` runs these tools:

| Step | Tool | Result |
| :-- | :-- | :-- |
| 1 | `funcy-import` | HIR translated to the `funcy` dialect |
| 2 | `funcy-opt` | `funcy` lowered to the standard MLIR dialects, then to the LLVM dialect; the list of passes is at the top of the script |
| 3 | `mlir-translate`, `opt` | optimised LLVM IR |
| 4 | `llc` | object file |
| 5 | `cc` | executable, linked with the runtime |

Useful options (`./funcyc.sh --help` lists all of them):
- `--keep-steps=DIR` saves the program after every pass. This is the best way to see what the compiler does.
- `--emit=mlir`, `--emit=llvm` or `--emit=obj` stops earlier.
- `--export-all --no-main` lets a C file call the compiled functions.
- With a release build, set `FUNCY_BUILD=build-release`.

For example, this compiles a tensor program from HIR, calls it from C and checks the results:
```sh
./funcyc.sh backend/examples/hir/tensors.hir backend/examples/hir/tensors.c \
    --export-all --no-main --run -o /tmp/tensors
```

## Tests
`test.sh` rebuilds the backend if needed, then runs the tests:
```sh
./test.sh
```
The tests are in three groups:

| Group | What it checks |
| :-- | :-- |
| `lit` | the IR printed by the importer and the passes (`backend/tests/`) |
| `abi` | the IR printed by the tensor ABI passes (`backend/examples/tensor-abi/` and `tensor-abi-lower/`) |
| `exec` | the results of programs that are compiled and run |

Select what to run by group, by name, or both:
```sh
./test.sh abi exec          # two groups
./test.sh -f closures       # every test with "closures" in its name
./test.sh abi -f 03 -v      # one tensor ABI test, with its output
./test.sh --list            # only list the tests
```
`./test.sh --help` lists all options. With a release build, set `FUNCY_BUILD=build-release`. Generated files go to the build directory or to a temporary directory, not to the source tree.

The frontend has no automated tests yet.

## Documentation
- [`docs/README.md`](docs/README.md): overview of the design
- [`docs/technical/ir-design.md`](docs/technical/ir-design.md): HIR, the format between the frontend and the backend
- [`docs/technical/builtins.md`](docs/technical/builtins.md): builtin functions
- [`backend/README.md`](backend/README.md): structure of the backend, and editor setup
