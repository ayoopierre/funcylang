#!/usr/bin/env bash
# Demo for the diploma seminar (pres2).
#
#   ./demo.sh [example]     example = fact (default) | hello | list
#
# 1. frontend (Rust):  .fl  -> HIR (JSON)
# 2. backend (MLIR):   HIR  -> object file -> executable (funcyc.sh)
# 3. run it
# 4. objdump of `fact`: the source is not even tail recursive
#    (n * fact (n - 1)), still LLVM (opt -O2) turns it into a loop.
#    We do no tail call optimisation ourselves.
set -euo pipefail

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
ex="${1:-fact}"
out="${DEMO_DIR:-$(mktemp -d)}"
frontend="$repo/frontend/target/debug/funcyc"

step() { printf '\n\033[1;34m== %s\033[0m\n' "$*"; }
pause() { [[ -n "${DEMO_NOPAUSE:-}" ]] || read -rp $'\033[2m[enter]\033[0m '; }

[[ -x "$frontend" ]] || (cd "$repo/frontend" && cargo build -q)

step "source: frontend/examples/$ex.fl"
grep -v '^\s*$' "$repo/frontend/examples/$ex.fl"
pause

step "frontend: $ex.fl -> $ex.hir"
(cd "$repo/frontend/examples" && "$frontend" "$ex.fl") > "$out/$ex.hir"
echo "$(wc -c < "$out/$ex.hir") bytes of HIR; first function:"
head -c 400 "$out/$ex.hir"; echo " ..."
pause

step "backend: $ex.hir -> funcy dialect (funcy-import)"
"$repo/build/bin/funcy-import" "$out/$ex.hir" | grep -m1 -A8 "func.func @$ex\b" || true
pause

step "backend: $ex.hir -> executable (funcyc.sh -O2)"
"$repo/funcyc.sh" "$out/$ex.hir" -o "$out/$ex"
"$out/$ex"
pause

[[ "$ex" == fact ]] || exit 0

step "objdump: whole program (functions are internal, fact 5 = 0x78 is folded)"
objdump -d --no-show-raw-insn "$out/fact" | awk '/<_lang_start>:/,/^$/' | head -12
pause

step "objdump: fact kept as a symbol (--export-all), -O0 vs -O2"
for o in -O0 -O2; do
  "$repo/funcyc.sh" "$out/fact.hir" --export-all $o -o "$out/fact$o"
  echo "--- $o"
  objdump -d --no-show-raw-insn "$out/fact$o" | awk '/<fact>:/,/^$/'
done
echo "output in $out"
