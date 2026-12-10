// RUN: funcy-opt %s --split-input-file --verify-diagnostics --funcy-rt-finalize

// A cast to a funcy type that is still used cannot be reconciled.
func.func private @sink(!funcy.pack)
func.func @leftover(%p: !llvm.ptr) -> !llvm.ptr {
  // expected-error @+1 {{internal: funcy type survived funcy-to-rt}}
  %c = builtin.unrealized_conversion_cast %p : !llvm.ptr to !funcy.pack
  func.call @sink(%c) : (!funcy.pack) -> ()
  return %p : !llvm.ptr
}

// -----

func.func @leftover_op() -> i8 {
  // expected-error @+1 {{internal: funcy op survived lowering}}
  %w = funcy.world
  %c = arith.constant 0 : i8
  return %c : i8
}
