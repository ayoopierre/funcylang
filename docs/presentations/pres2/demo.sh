#!/usr/bin/env bash
# Demo for the diploma seminar (pres2): every compilation step of one example.
#
#   ./demo.sh [example] [symbol...]
#
#   example   fact (default) | hello | list   (frontend/examples/<example>.fl)
#   symbol    functions / CAFs shown after every step
#             (default: fact -> "fact _func_3 main _lang_start", hello -> "main _lang_start",
#              list -> "_func_10 main"; _func_3 is the operator ==, _func_10 is ++)
#
# Steps:
#   1. frontend (Rust)    .fl -> HIR (JSON)
#   2. backend  (MLIR)    funcy-import, then every pass of funcyc.sh one by one
#                         (funcyc.sh --keep-steps); after each step a chosen
#                         symbol is printed only if the step changed it
#   3. LLVM               mlir-translate, opt -O2, llc
#   4. link, run, objdump of `fact`: the source is not even tail recursive
#      (n * fact (n - 1)), still LLVM turns it into a loop. We do no tail call
#      optimisation ourselves.
#
# Environment: DEMO_NOPAUSE=1 (do not wait for enter), DEMO_DIR=<dir> (output dir)
set -euo pipefail

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
ex="${1:-fact}"; shift || true
if (($#)); then syms=("$@"); else
  case "$ex" in
    fact) syms=(fact _func_3 main _lang_start) ;; list) syms=(_func_10 main) ;;
    *) syms=(main _lang_start) ;;
  esac
fi
out="${DEMO_DIR:-$(mktemp -d)}"
steps="$out/steps"
frontend="$repo/frontend/target/debug/funcyc"

step() { printf '\n\033[1;34m== %s\033[0m\n' "$*"; }
note() { printf '\033[2m%s\033[0m\n' "$*"; }
pause() { [[ -n "${DEMO_NOPAUSE:-}" ]] || read -rp $'\033[2m[enter]\033[0m '; }

# extract <file> <symbol>: the definition(s) of <symbol> and of <symbol>$... helpers
# (CAF getters, trampolines) in MLIR, LLVM IR or assembly.
extract() {
  case "$1" in
    *.s) awk -v n="$2" '$0 ~ "^\"?" n "(\\$[a-z0-9]+)?\"?:" {p=1} p {print} p && /^\.Lfunc_end/ {p=0}' "$1" ;;
    *) awk -v n="$2" '
      !p && $0 ~ "^ *(func\\.func|llvm\\.func|funcy\\.caf|llvm\\.mlir\\.global|define|@)[^@]*@?\"?" n "(\\$[a-z0-9]+)?\"?[ (:=]" {
        if ($0 !~ /\{ *$/) { print; next }
        p = 1; match($0, /^ */); ind = RLENGTH; print; next }
      p { print; if ($0 ~ "^ {" ind "}} *$") p = 0 }' "$1" ;;
  esac
}

# what each step does (keys: step names from funcyc.sh --keep-steps)
declare -A what=(
  [funcy-import]="HIR (JSON) -> funcy dialect + func/arith/scf; one op per HIR node"
  [funcy-to-std]="builtins funcy.* -> arith / linalg / tensor"
  [funcy-rt-prepare]="module symbols: CAF globals + \$get getters, closure trampolines \$clo<k>"
  [funcy-to-rt]="pack/match, closures, IO, error -> llvm ops + calls to libfuncyrt"
  [funcy-rt-finalize]="drop funcy casts and attributes, internal linkage; no funcy left"
  [convert-elementwise-to-linalg]="element-wise ops on tensors -> linalg.generic"
  [one-shot-bufferize]="tensor values -> memref buffers"
  [convert-linalg-to-loops]="linalg -> scf.for loops (the pattern driver also hoists constants)"
  [convert-scf-to-cf]="structured scf.if / index_switch -> basic blocks (cf.cond_br, cf.switch)"
  [expand-strided-metadata]="memref metadata -> plain arithmetic"
  [lower-affine]="affine maps -> arith"
  [convert-to-llvm]="everything -> llvm dialect"
  [reconcile-unrealized-casts]="remove the last type-conversion casts"
  [mlir-translate]="llvm dialect -> LLVM IR"
  [opt-O2]="LLVM optimiser: inlining, constant folding, tail recursion elimination"
  [llc-O2]="LLVM IR -> x86-64 assembly"
)

[[ -x "$frontend" ]] || (cd "$repo/frontend" && cargo build -q)

# ------------------------------------------------------------------ frontend
step "source: frontend/examples/$ex.fl"
grep -v '^\s*$' "$repo/frontend/examples/$ex.fl"
pause

step "frontend: $ex.fl -> $ex.hir"
(cd "$repo/frontend/examples" && "$frontend" "$ex.fl") > "$out/$ex.hir"
note "$(wc -c < "$out/$ex.hir") bytes of JSON; function '${syms[0]}':"
python3 -c '
import json, sys
p = json.load(open(sys.argv[1]))
f = [f for f in p["funcs"] + p["cafs"] if f["name"] == sys.argv[2]]
print(json.dumps(f[0], indent=1)[:1200] if f else "(not found)")' "$out/$ex.hir" "${syms[0]}"
pause

# ------------------------------------------------------------------ backend
rm -rf "$steps"
"$repo/funcyc.sh" "$out/$ex.hir" -O2 --keep-steps="$steps" -o "$out/$ex"

prev=""
declare -A last=()   # symbol -> its text after the previous step
for f in "$steps"/*; do
  name="$(basename "$f")"; name="${name#*-}"; name="${name%.*}"
  step "$(basename "$f" | cut -d- -f1). $name: ${what[$name]:-}"
  if [[ -n "$prev" && "${prev##*.}" == "${f##*.}" ]] && cmp -s <(grep -v '^; ModuleID' "$prev") <(grep -v '^; ModuleID' "$f"); then
    note "(module unchanged: nothing to do for this program)"
  else
    [[ -z "$prev" ]] || note "$(diff "$prev" "$f" | grep -c '^[<>]' || true) lines changed in the whole module"
    for s in "${syms[@]}"; do
      body="$(extract "$f" "$s")"
      if [[ -z "$body" ]]; then
        [[ "${last[$s]-x}" == "" ]] || note "@$s: gone (inlined or folded away)"
      elif [[ "$body" == "${last[$s]:-}" ]]; then
        note "@$s: unchanged"
      else
        echo "$body" | head -45
      fi
      last[$s]="$body"
    done
  fi
  prev="$f"
  pause
done
note "every step is kept in $steps"

# ------------------------------------------------------------------ result
step "link with libfuncyrt and run"
"$out/$ex"
pause

[[ "$ex" == fact ]] || exit 0

step "objdump: whole program (fact 5 = 0x78 is computed at compile time)"
objdump -d --no-show-raw-insn "$out/fact" | awk '/<_lang_start>:/,/^$/' | head -12
pause

step "objdump: fact kept as a symbol (--export-all), -O0 vs -O2"
for o in -O0 -O2; do
  "$repo/funcyc.sh" "$out/fact.hir" --export-all $o -o "$out/fact$o"
  echo "--- $o"
  objdump -d --no-show-raw-insn "$out/fact$o" | awk '/<fact>:/,/^$/'
done
note "output in $out"
