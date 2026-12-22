#!/usr/bin/env bash
# funcyc.sh - compile a HIR file to a native executable (doc 05 §3.1 pipeline).
#
#   ./funcyc.sh prog.hir [-o out] [-O0|-O1|-O2|-O3] [--emit=mlir|llvm|obj|exe]
#               [--export-all] [--no-main] [--run] [extra.c|extra.o ...]
#
#   -O<n>         LLVM optimisation level for opt and llc (default -O2);
#                 -O0 skips opt
#
#   --emit=mlir   stop after the MLIR pipeline (LLVM dialect)  -> out.mlir
#   --emit=llvm   stop after mlir-translate (+ opt)             -> out.ll
#   --emit=obj    stop after llc                                -> out.o
#   --emit=exe    link against the runtime (default)            -> out
#   --export-all  keep every function external (C harnesses)
#   --no-main     do not link libfuncyrt_main.a (a C file provides main)
#   --run         run the executable afterwards; its exit code is returned
#   --keep-steps=DIR  write the IR after every step into DIR
#                 (00-funcy-import.mlir, 01-funcy-to-std.mlir, ..., NN-llc.s)
#
# Environment overrides:
#   FUNCY_BUILD  build dir with bin/funcy-{import,opt} and lib/libfuncyrt*.a
#                (default: <repo>/build)
#   LLVM_BIN     dir with mlir-translate, opt and llc (default: derived from
#                LLVM_DIR in $FUNCY_BUILD/CMakeCache.txt)
#   CC           C compiler/linker driver (default: cc)
set -euo pipefail

usage() { sed -n '2,25p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
die() { echo "funcyc: $*" >&2; exit 1; }

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
FUNCY_BUILD="${FUNCY_BUILD:-$repo/build}"
CC="${CC:-cc}"

if [[ -z "${LLVM_BIN:-}" ]]; then
  llvm_dir="$(sed -n 's/^LLVM_DIR:[A-Z]*=//p' "$FUNCY_BUILD/CMakeCache.txt" 2>/dev/null || true)"
  [[ -n "$llvm_dir" ]] || die "cannot find LLVM_DIR in $FUNCY_BUILD/CMakeCache.txt; set LLVM_BIN"
  LLVM_BIN="$(cd "$llvm_dir/../../.." && pwd)/bin" # <llvm-build>/lib/cmake/llvm -> <llvm-build>/bin
fi

input="" out="" olevel=2 emit="exe" steps="" export_all=0 no_main=0 run=0
extra=()
while (($#)); do
  case "$1" in
    -h|--help) usage ;;
    -o) [[ $# -ge 2 ]] || die "-o needs an argument"; out="$2"; shift ;;
    -O[0-3]) olevel="${1#-O}" ;;
    --emit=*) emit="${1#--emit=}" ;;
    --export-all) export_all=1 ;;
    --no-main) no_main=1 ;;
    --run) run=1 ;;
    --keep-steps=*) steps="${1#--keep-steps=}" ;;
    -*) die "unknown option '$1'" ;;
    *.hir) [[ -z "$input" ]] || die "only one .hir input is supported"; input="$1" ;;
    *) extra+=("$1") ;;
  esac
  shift
done

[[ -n "$input" ]] || usage 1
[[ -f "$input" ]] || die "no such file: $input"
case "$emit" in mlir|llvm|obj|exe) ;; *) die "bad --emit=$emit" ;; esac
((run == 0)) || [[ "$emit" == exe ]] || die "--run needs --emit=exe"

base="$(basename "$input" .hir)"
if [[ -z "$out" ]]; then
  case "$emit" in
    mlir) out="$base.mlir" ;; llvm) out="$base.ll" ;; obj) out="$base.o" ;; exe) out="$base" ;;
  esac
fi

for tool in "$FUNCY_BUILD/bin/funcy-import" "$FUNCY_BUILD/bin/funcy-opt" \
            "$LLVM_BIN/mlir-translate" "$LLVM_BIN/opt" "$LLVM_BIN/llc"; do
  [[ -x "$tool" ]] || die "missing tool: $tool (build first: cmake --build build)"
done

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

finalize="--funcy-rt-finalize"
((export_all == 0)) || finalize="--funcy-rt-finalize=export-all=1"

passes=(
  --funcy-to-std
  --funcy-rt-prepare
  --funcy-to-rt
  "$finalize"
  --convert-elementwise-to-linalg
  --one-shot-bufferize="bufferize-function-boundaries function-boundary-type-conversion=identity-layout-map"
  --convert-linalg-to-loops
  --convert-scf-to-cf
  --expand-strided-metadata
  --lower-affine
  --convert-to-llvm
  --reconcile-unrealized-casts
)

# keep_step <file> <name>: copy <file> to $steps/NN-<name>.<ext> (only with --keep-steps)
nstep=0
keep_step() {
  [[ -n "$steps" ]] || return 0
  printf -v n '%02d' "$nstep"; nstep=$((nstep + 1))
  cp "$1" "$steps/$n-$2.${1##*.}"
}
[[ -z "$steps" ]] || mkdir -p "$steps"

# 1. HIR -> funcy -> std + runtime -> LLVM dialect
"$FUNCY_BUILD/bin/funcy-import" "$input" > "$tmp/$base.funcy.mlir"
keep_step "$tmp/$base.funcy.mlir" funcy-import
if [[ -z "$steps" ]]; then
  "$FUNCY_BUILD/bin/funcy-opt" "$tmp/$base.funcy.mlir" "${passes[@]}" -o "$tmp/$base.llvm.mlir"
else # one pass at a time, so that every intermediate module is kept
  cp "$tmp/$base.funcy.mlir" "$tmp/cur.mlir"
  for pass in "${passes[@]}"; do
    "$FUNCY_BUILD/bin/funcy-opt" "$tmp/cur.mlir" "$pass" -o "$tmp/next.mlir"
    mv "$tmp/next.mlir" "$tmp/cur.mlir"
    name="${pass#--}"; keep_step "$tmp/cur.mlir" "${name%%=*}"
  done
  mv "$tmp/cur.mlir" "$tmp/$base.llvm.mlir"
fi
[[ "$emit" != mlir ]] || { cp "$tmp/$base.llvm.mlir" "$out"; exit 0; }

# 2. LLVM dialect -> LLVM IR (-> optimised LLVM IR)
"$LLVM_BIN/mlir-translate" --mlir-to-llvmir "$tmp/$base.llvm.mlir" -o "$tmp/$base.ll"
keep_step "$tmp/$base.ll" mlir-translate
if ((olevel > 0)); then
  "$LLVM_BIN/opt" -O"$olevel" -S "$tmp/$base.ll" -o "$tmp/$base.opt.ll"
  mv "$tmp/$base.opt.ll" "$tmp/$base.ll"
  keep_step "$tmp/$base.ll" "opt-O$olevel"
fi
[[ "$emit" != llvm ]] || { cp "$tmp/$base.ll" "$out"; exit 0; }

# 3. LLVM IR -> object
"$LLVM_BIN/llc" -O"$olevel" -filetype=obj -relocation-model=pic "$tmp/$base.ll" -o "$tmp/$base.o"
if [[ -n "$steps" ]]; then
  "$LLVM_BIN/llc" -O"$olevel" -filetype=asm -relocation-model=pic "$tmp/$base.ll" -o "$tmp/$base.s"
  keep_step "$tmp/$base.s" "llc-O$olevel"
fi
[[ "$emit" != obj ]] || { cp "$tmp/$base.o" "$out"; exit 0; }

# 4. link against the runtime (main first: it references _lang_start and the runtime)
libs=()
((no_main == 1)) || libs+=("$FUNCY_BUILD/lib/libfuncyrt_main.a")
libs+=("$FUNCY_BUILD/lib/libfuncyrt.a")
for lib in "${libs[@]}"; do [[ -f "$lib" ]] || die "missing runtime library: $lib"; done
"$CC" "$tmp/$base.o" "${extra[@]}" "${libs[@]}" \
  -I"$repo/backend/runtime/include" -o "$out"

if ((run == 1)); then
  case "$out" in */*) exe="$out" ;; *) exe="./$out" ;; esac
  exec "$exe"
fi
