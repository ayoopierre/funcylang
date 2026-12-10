// RUN: funcy-opt %s --funcy-rt-finalize="export=foo" | FileCheck %s
// RUN: funcy-opt %s --funcy-rt-finalize="export-all=1" | FileCheck %s --check-prefix=ALL

// Only used runtime declarations survive.
// CHECK-DAG: llvm.func @funcy_rt_alloc
// CHECK-NOT: llvm.func @funcy_rt_error
// CHECK-NOT: llvm.func @funcy_rt_putchar
llvm.func @funcy_rt_alloc(i64) -> (!llvm.ptr {llvm.noalias}) attributes {no_unwind}
llvm.func @funcy_rt_error(!llvm.ptr) attributes {no_unwind, noreturn}
llvm.func @funcy_rt_putchar(i8) attributes {no_unwind}

// Exported: stays public, attributes stripped.
// CHECK-LABEL: func.func @foo(%{{.*}}: i32) -> i32 {
// ALL-LABEL:   func.func @foo(
func.func @foo(%a: i32 {funcy.usage = #funcy.usage<once>}) -> i32 {
  return %a : i32
}

// Not exported: internal; the round-trip cast through a funcy type is gone.
// CHECK:       func.func private @bar(%[[P:.*]]: !llvm.ptr) -> !llvm.ptr attributes {llvm.linkage = #llvm.linkage<internal>}
// CHECK-NOT:   unrealized_conversion_cast
// CHECK:       return %[[P]]
// ALL-LABEL:   func.func @bar(
// ALL-NOT:     llvm.linkage
func.func @bar(%p: !llvm.ptr) -> !llvm.ptr {
  %c = builtin.unrealized_conversion_cast %p : !llvm.ptr to !funcy.closure<(i32) -> i32>
  %q = builtin.unrealized_conversion_cast %c : !funcy.closure<(i32) -> i32> to !llvm.ptr
  %n = arith.constant 8 : i64
  %b = llvm.call @funcy_rt_alloc(%n) : (i64) -> !llvm.ptr
  return %q : !llvm.ptr
}

// The entry point is always external.
// CHECK-LABEL: func.func @_lang_start() -> i8 {
func.func @_lang_start() -> i8 {
  %w = arith.constant 0 : i8
  return %w : i8
}

// Declarations keep their linkage; non-funcy casts are left for
// reconcile-unrealized-casts.
// CHECK: func.func private @ext(i32) -> i32
// CHECK-NOT: llvm.linkage
func.func private @ext(i32) -> i32

// CHECK-LABEL: func.func private @code
// CHECK: unrealized_conversion_cast %{{.*}} : (i32) -> i32 to !llvm.ptr
func.func @code() -> !llvm.ptr {
  %f = func.constant @ext : (i32) -> i32
  %p = builtin.unrealized_conversion_cast %f : (i32) -> i32 to !llvm.ptr
  return %p : !llvm.ptr
}
