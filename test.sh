#!/usr/bin/env bash
# Runs the backend tests. Run ./test.sh --help for usage.
#
# There are three groups of tests. Each one has a function below that runs it:
#   run_lit_group   backend/tests: does the compiler print the expected IR?
#   run_abi_group   backend/examples/tensor-abi*: the same, for the tensor ABI passes
#   run_exec_group  compile programs, run them, and check the values
#
# To add a tensor ABI test, add a .mlir file with a RUN line to one of the folders.
# To add a program, add a run_test line to run_exec_group.

# Treat unset variables as errors, and let a pipe fail if any part of it fails.
# There is no "set -e" here: after a failed test we want to run the next one.
set -uo pipefail

ALL_GROUPS=(lit abi exec)

# ------------------------------------------------------------------ Helpers

usage() {
  cat <<'END'
test.sh - run the backend tests

  ./test.sh [options] [group ...]

Groups (default: all of them):
  lit     IR printed by the importer and the passes (backend/tests)
  abi     IR printed by the tensor ABI passes (backend/examples/tensor-abi*)
  exec    programs that are compiled and run, with their results checked

Options:
  -f, --filter TEXT   run only tests whose name contains TEXT (a regular expression)
  -l, --list          list the tests, do not run them
  -v, --verbose       show the output of every test, not only of failed ones
  --no-build          do not rebuild the compiler first
  -h, --help          show this help

Examples:
  ./test.sh                  everything
  ./test.sh abi exec         two groups
  ./test.sh -f closures      every test with "closures" in its name
  ./test.sh abi -f 03 -v     one tensor ABI test, with its output

Environment variables:
  FUNCY_BUILD  build directory (default: build/ next to this script)
  LLVM_BIN     directory with llvm-lit and FileCheck
                 (default: the LLVM that FUNCY_BUILD was configured with)
END
}

# die MESSAGE: print an error and stop.
die() {
  echo "test.sh: $*" >&2
  exit 2
}

# run_test NAME COMMAND...
# Runs COMMAND and reports the test as passed if it returns 0. The output is
# shown only when the test fails, or with --verbose.
run_test() {
  local name="$1"
  shift # what is left in "$@" is the command

  if [[ ! "$name" =~ $filter ]]; then
    return
  fi
  if [[ "$list_only" == yes ]]; then
    echo "$name"
    return
  fi

  local output
  if output="$("$@" 2>&1)"; then
    echo "  ok    $name"
    passed=$((passed + 1))
    if [[ "$verbose" == no ]]; then
      output=""
    fi
  else
    echo "  FAIL  $name"
    failed_tests+=("$name")
  fi

  if [[ -n "$output" ]]; then
    echo "$output" | sed 's/^/        /' # indent it
  fi
}

# ------------------------------------------------------------------- Groups

# lit finds and runs the tests itself. We ask it for the names, so that every
# test can be selected and reported like the ones in the other groups.
run_lit_group() {
  local lit=("$LLVM_BIN/llvm-lit"
    --param "funcy_bin=$FUNCY_BUILD/bin" --param "llvm_bin=$LLVM_BIN")

  # lit prints "  funcy :: import/ex1.test"; keep only "import/ex1.test".
  local tests
  tests="$("${lit[@]}" --show-tests backend/tests | sed -n 's/^ *funcy :: //p')"
  [[ -n "$tests" ]] || die "lit found no tests in backend/tests"

  local test
  for test in $tests; do
    run_test "lit/$test" "${lit[@]}" -v "backend/tests/$test"
  done
}

run_abi_group() {
  local file folder
  for file in backend/examples/tensor-abi/*.mlir backend/examples/tensor-abi-lower/*.mlir; do
    folder="$(basename "$(dirname "$file")")"
    run_test "abi/$folder/$(basename "$file" .mlir)" run_line_of "$file"
  done
}

# run_line_of FILE: run the command from the line "// RUN: ..." of FILE.
# In that line, %s stands for the file itself.
run_line_of() {
  local file="$1" command
  command="$(sed -n 's|^// RUN: *||p' "$file")"
  if [[ -z "$command" ]]; then
    echo "no RUN line in $file"
    return 1
  fi
  eval "${command//%s/$file}"
}

run_exec_group() {
  run_test exec/tensor-abi backend/examples/tensor-abi-lower/run/run.sh
  run_test exec/tensors-O0 run_with_c_host tensors -O0
  run_test exec/tensors-O2 run_with_c_host tensors -O2
  run_test exec/zip-with-O0 run_with_c_host zip-with -O0
  run_test exec/zip-with-O2 run_with_c_host zip-with -O2
  run_test exec/gc-O0 run_with_c_host gc -O0
  run_test exec/gc-O2 run_with_c_host gc -O2
}

# run_with_c_host NAME OPTION...
# Compile NAME.hir, link it with NAME.c, and run it. The C file checks the values.
run_with_c_host() {
  local name="$1"
  shift
  ./funcyc.sh "backend/examples/hir/$name.hir" "backend/examples/hir/$name.c" "$@" \
    --export-all --no-main --run -o "$tmp/$name"
}

# ------------------------------------------------------------------ Options

groups=()
filter="" # an empty filter matches every name
list_only=no
verbose=no
build=yes

while [[ $# -gt 0 ]]; do
  case "$1" in
    -h | --help)    usage; exit 0 ;;
    -f | --filter)  [[ $# -ge 2 ]] || die "$1 needs an argument"
                    filter="$2"; shift ;;
    -l | --list)    list_only=yes ;;
    -v | --verbose) verbose=yes ;;
    --no-build)     build=no ;;
    lit | abi | exec) groups+=("$1") ;;
    *)              die "unknown option or group '$1' (see ./test.sh --help)" ;;
  esac
  shift
done

if [[ ${#groups[@]} -eq 0 ]]; then
  groups=("${ALL_GROUPS[@]}")
fi

# -------------------------------------------------------------------- Setup

# Work from the root of the repository, wherever the script was called from.
cd "$(dirname "${BASH_SOURCE[0]}")" || exit 2

FUNCY_BUILD="$(realpath "${FUNCY_BUILD:-build}")"
cache="$FUNCY_BUILD/CMakeCache.txt"
[[ -f "$cache" ]] || die "$FUNCY_BUILD is not configured (see README.md, Building funcylang)"

# CMake remembers which LLVM we were built with, as <llvm>/lib/cmake/llvm.
if [[ -z "${LLVM_BIN:-}" ]]; then
  llvm_dir="$(sed -n 's/^LLVM_DIR:[A-Z]*=//p' "$cache")"
  [[ -n "$llvm_dir" ]] || die "cannot find LLVM_DIR in $cache; set LLVM_BIN"
  LLVM_BIN="$(realpath "$llvm_dir/../../..")/bin"
fi
for tool in llvm-lit FileCheck; do
  [[ -x "$LLVM_BIN/$tool" ]] || die "missing tool: $LLVM_BIN/$tool"
done

# funcyc.sh and run.sh read these two; the RUN lines find their tools in PATH.
export FUNCY_BUILD LLVM_BIN
export PATH="$FUNCY_BUILD/bin:$LLVM_BIN:$PATH"

# Temporary files go here; the directory is deleted when the script ends.
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# --------------------------------------------------------------------- Run

if [[ "$build" == yes && "$list_only" == no ]]; then
  echo "building..."
  if ! cmake --build "$FUNCY_BUILD" >"$tmp/build.log" 2>&1; then
    cat "$tmp/build.log"
    die "the build failed, no tests were run"
  fi
fi

passed=0
failed_tests=()

for group in "${groups[@]}"; do
  if [[ "$list_only" == no ]]; then
    echo "$group"
  fi
  "run_${group}_group"
done

if [[ "$list_only" == yes ]]; then
  exit 0
fi

# ----------------------------------------------------------------- Summary

echo
if [[ $((passed + ${#failed_tests[@]})) -eq 0 ]]; then
  die "no test matches '$filter' (see ./test.sh --list)"
fi

echo "$passed passed, ${#failed_tests[@]} failed"
if [[ ${#failed_tests[@]} -gt 0 ]]; then
  printf '  %s\n' "${failed_tests[@]}"
  exit 1
fi
