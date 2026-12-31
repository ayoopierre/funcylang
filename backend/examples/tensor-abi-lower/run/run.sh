#!/usr/bin/env bash
# Compile kernels.mlir, link it with host.c and the runtime, and run it.
#   FUNCY_BUILD  build dir with bin/funcy-opt and lib/libfuncyrt.a, lib/libgc.a (default: build/)
#   LLVM_BIN     dir with mlir-translate and llc (default: from CMakeCache.txt)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
build="${FUNCY_BUILD:-$here/../../../../build}"
if [[ -z "${LLVM_BIN:-}" ]]; then
  mlir_dir="$(sed -n 's/^MLIR_DIR:[^=]*=//p' "$build/CMakeCache.txt")"
  LLVM_BIN="$(cd "$mlir_dir/../../../bin" && pwd)"
fi
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

"$build/bin/funcy-opt" "$here/kernels.mlir" \
  --funcy-to-std \
  --funcy-tensor-abi \
  --funcy-rt-prepare \
  --funcy-to-rt \
  --funcy-tensor-abi-lower \
  --funcy-rt-finalize=export-all=1 \
  --convert-elementwise-to-linalg \
  --eliminate-empty-tensors \
  --one-shot-bufferize="bufferize-function-boundaries function-boundary-type-conversion=identity-layout-map" \
  --convert-linalg-to-loops \
  --convert-scf-to-cf \
  --expand-strided-metadata \
  --lower-affine \
  --finalize-memref-to-llvm="use-generic-functions=1 use-aligned-alloc=1" \
  --convert-to-llvm \
  --reconcile-unrealized-casts \
  -o "$tmp/kernels.llvm.mlir"
"$LLVM_BIN/mlir-translate" --mlir-to-llvmir "$tmp/kernels.llvm.mlir" -o "$tmp/kernels.ll"
"$LLVM_BIN/llc" -O2 --relocation-model=pic -filetype=obj "$tmp/kernels.ll" -o "$tmp/kernels.o"
"${CC:-cc}" -Wall -Wextra "$here/host.c" "$tmp/kernels.o" "$build/lib/libfuncyrt.a" "$build/lib/libgc.a" -o "$tmp/test"
"$tmp/test"
