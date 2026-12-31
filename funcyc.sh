#!/usr/bin/env bash
# Compiles a HIR file to a native executable. Run ./funcyc.sh --help for usage.
#
# The script reads top to bottom:
#   PASSES              the MLIR passes, in order   <- edit this to change the pipeline
#   Options             read the command line
#   Tools               find the compiler binaries
#   Step 1 .. Step 5    .hir -> MLIR -> LLVM IR -> object file -> executable -> run
#
# Every step writes one numbered file, and the next step reads it.

# Stop at the first command that fails, and treat unset variables as errors.
set -euo pipefail

# ------------------------------------------------------------------- PASSES
# funcy-rt-finalize is written without its option here; --export-all adds it.

PASSES=(
  # funcy dialect -> standard dialects + runtime calls
  --funcy-to-std              # builtins -> arith / linalg / tensor
  --funcy-tensor-abi          # tensors become pointers at function, closure, pack... boundaries
  --funcy-rt-prepare          # declare the runtime functions
  --funcy-to-rt               # packs, closures, IO, error -> llvm ops + runtime calls
  --funcy-tensor-abi-lower    # tensor_view / tensor_publish -> memory operations
  --funcy-rt-finalize         # clean up; no funcy op may be left after this

  # tensors -> memory buffers
  --convert-elementwise-to-linalg
  --eliminate-empty-tensors   # write results straight into their final buffer
  --one-shot-bufferize="bufferize-function-boundaries function-boundary-type-conversion=identity-layout-map"

  # loops -> basic blocks -> LLVM dialect
  --convert-linalg-to-loops
  --convert-scf-to-cf
  --expand-strided-metadata
  --lower-affine
  --finalize-memref-to-llvm="use-generic-functions=1 use-aligned-alloc=1"
  --convert-to-llvm
  --reconcile-unrealized-casts
)

# ------------------------------------------------------------------ Helpers

usage() {
  cat <<'END'
funcyc.sh - compile a HIR file to a native executable

  ./funcyc.sh prog.hir [options] [extra.c|extra.o ...]

  -o FILE           output file (default: the input's name, in the current directory)
  -O0 .. -O3        LLVM optimisation level (default: -O2)
  --emit=KIND       where to stop:
                      mlir   after the MLIR passes (LLVM dialect)
                      llvm   after LLVM IR is generated and optimised
                      obj    after the object file
                      exe    after linking with the runtime (default)
  --run             run the executable afterwards and return its exit code
  --export-all      keep every function visible, so that C code can call it
  --no-main         do not link the runtime's main (a C file provides it)
  --keep-steps=DIR  keep the output of every step in DIR
                      (00-funcy-import.mlir, 01-funcy-to-std.mlir, ...)

Environment variables:
  FUNCY_BUILD  build directory (default: build/ next to this script)
  LLVM_BIN     directory with mlir-translate, opt and llc
                 (default: the LLVM that FUNCY_BUILD was configured with)
  CC           C compiler used for linking (default: cc)
END
}

# die MESSAGE: print an error and stop.
die() {
  echo "funcyc: $*" >&2
  exit 1
}

# run_step NAME EXTENSION COMMAND...
# Runs COMMAND on the current file. The result, NN-NAME.EXTENSION, becomes the
# current file for the next step.
run_step() {
  local name="$1" extension="$2"
  shift 2 # what is left in "$@" is the command
  local output
  output="$steps_dir/$(printf '%02d' "$step_number")-$name.$extension"

  "$@" "$current" -o "$output" || die "step '$name' failed"

  current="$output"
  step_number=$((step_number + 1))
}

# stop_here_if KIND: with --emit=KIND, save the current file as the output and stop.
stop_here_if() {
  if [[ "$emit" == "$1" ]]; then
    cp "$current" "$out"
    exit 0
  fi
}

# ------------------------------------------------------------------ Options

input=""
out=""
opt_level=2
emit=exe
keep_steps_dir=""
export_all=no
link_main=yes
run=no
extra_files=() # C sources and objects to link in

while [[ $# -gt 0 ]]; do
  case "$1" in
    -h | --help)    usage; exit 0 ;;
    -o)             [[ $# -ge 2 ]] || die "-o needs an argument"
                    out="$2"; shift ;;
    -O[0-3])        opt_level="${1#-O}" ;;          # the text after "-O"
    --emit=*)       emit="${1#--emit=}" ;;
    --keep-steps=*) keep_steps_dir="${1#--keep-steps=}" ;;
    --export-all)   export_all=yes ;;
    --no-main)      link_main=no ;;
    --run)          run=yes ;;
    -*)             die "unknown option '$1'" ;;
    *.hir)          [[ -z "$input" ]] || die "only one .hir input is supported"
                    input="$1" ;;
    *)              extra_files+=("$1") ;;
  esac
  shift
done

if [[ -z "$input" ]]; then
  usage
  exit 1
fi
[[ -f "$input" ]] || die "no such file: $input"
if [[ "$run" == yes && "$emit" != exe ]]; then
  die "--run needs --emit=exe"
fi

# The default output name depends on where we stop.
base="$(basename "$input" .hir)"
case "$emit" in
  mlir) default_out="$base.mlir" ;;
  llvm) default_out="$base.ll" ;;
  obj)  default_out="$base.o" ;;
  exe)  default_out="$base" ;;
  *)    die "bad --emit=$emit" ;;
esac
out="${out:-$default_out}"

# -------------------------------------------------------------------- Tools

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)" # the directory of this script
FUNCY_BUILD="${FUNCY_BUILD:-$repo/build}"
CC="${CC:-cc}"

# CMake remembers which LLVM we were built with, as <llvm>/lib/cmake/llvm.
if [[ -z "${LLVM_BIN:-}" ]]; then
  cache="$FUNCY_BUILD/CMakeCache.txt"
  llvm_dir="$(sed -n 's/^LLVM_DIR:[A-Z]*=//p' "$cache" 2>/dev/null || true)"
  [[ -n "$llvm_dir" ]] || die "cannot find LLVM_DIR in $cache; set LLVM_BIN"
  LLVM_BIN="$(cd "$llvm_dir/../../.." && pwd)/bin"
fi

funcy_import="$FUNCY_BUILD/bin/funcy-import"
funcy_opt="$FUNCY_BUILD/bin/funcy-opt"
mlir_translate="$LLVM_BIN/mlir-translate"
llvm_opt="$LLVM_BIN/opt"
llc="$LLVM_BIN/llc"

for tool in "$funcy_import" "$funcy_opt" "$mlir_translate" "$llvm_opt" "$llc"; do
  [[ -x "$tool" ]] || die "missing tool: $tool (build first: cmake --build build)"
done

# Temporary files go here; the directory is deleted when the script ends.
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

steps_dir="${keep_steps_dir:-$tmp}"
mkdir -p "$steps_dir"
step_number=0
current="$input"

# ------------------------------------------------ Step 1: HIR -> LLVM dialect

# funcy-import can only print its result, so wrap it to accept "-o FILE" like the
# other tools: run_step calls it as  import_hir INPUT -o OUTPUT.
import_hir() {
  "$funcy_import" "$1" >"$3"
}

run_step funcy-import mlir import_hir

for pass in "${PASSES[@]}"; do
  name="${pass#--}"   # remove the leading "--"
  name="${name%%=*}"  # remove the pass options, if any
  if [[ "$name" == funcy-rt-finalize && "$export_all" == yes ]]; then
    pass="--funcy-rt-finalize=export-all=1"
  fi
  run_step "$name" mlir "$funcy_opt" "$pass"
done

stop_here_if mlir

# ------------------------------------------------ Step 2: LLVM dialect -> LLVM IR

run_step mlir-translate ll "$mlir_translate" --mlir-to-llvmir
if [[ "$opt_level" != 0 ]]; then
  run_step "opt-O$opt_level" ll "$llvm_opt" "-O$opt_level" -S
fi

stop_here_if llvm

# ------------------------------------------------ Step 3: LLVM IR -> object file

llc_flags=("-O$opt_level" -relocation-model=pic)
object="$tmp/$base.o"
"$llc" "${llc_flags[@]}" -filetype=obj "$current" -o "$object"

# The assembly is only for reading, so make it only when the steps are kept.
if [[ -n "$keep_steps_dir" ]]; then
  run_step "llc-O$opt_level" s "$llc" "${llc_flags[@]}" -filetype=asm
fi

current="$object"
stop_here_if obj

# ------------------------------------------------ Step 4: link with the runtime

# The order matters, each library comes before the ones it uses:
# main -> runtime -> garbage collector.
libraries=("$FUNCY_BUILD/lib/libfuncyrt.a" "$FUNCY_BUILD/lib/libgc.a")
if [[ "$link_main" == yes ]]; then
  libraries=("$FUNCY_BUILD/lib/libfuncyrt_main.a" "${libraries[@]}")
fi
for library in "${libraries[@]}"; do
  [[ -f "$library" ]] || die "missing runtime library: $library"
done

"$CC" "$object" "${extra_files[@]}" "${libraries[@]}" \
  -I"$repo/backend/runtime/include" -o "$out"

# ------------------------------------------------ Step 5: run

if [[ "$run" == yes ]]; then
  # A bare name would be looked up in PATH, so run it as ./name.
  if [[ "$out" != */* ]]; then
    out="./$out"
  fi
  "$out" # the script returns the program's exit code
fi
