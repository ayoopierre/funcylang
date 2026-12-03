// RUN: funcy-opt %s -split-input-file -verify-diagnostics

func.func @add(%a: i32, %b: i32) -> i32 {
  return %a : i32
}
func.func @bad_capture(%x: i8) {
  // expected-error @+1 {{capture #0 type mismatch}}
  %0 = funcy.closure_create @add(%x) : (i8) -> !funcy.closure<(i32) -> i32>
  return
}

// -----

func.func @add(%a: i32, %b: i32) -> i32 {
  return %a : i32
}
func.func @bad_rest(%x: i32) {
  // expected-error @+1 {{closure signature}}
  %0 = funcy.closure_create @add(%x) : (i32) -> !funcy.closure<(i8) -> i32>
  return
}

// -----

func.func @add(%a: i32, %b: i32) -> i32 {
  return %a : i32
}
func.func @bad_arity() {
  // expected-error @+1 {{must match the arity of the callee}}
  %0 = funcy.closure_create @add() : () -> !funcy.closure<(i32) -> i32>
  return
}

// -----

func.func @bad_app(%f: !funcy.closure<(i32) -> i32>, %x: i8) -> i32 {
  // expected-error @+1 {{argument types do not match closure signature}}
  %0 = funcy.closure_app %f(%x) : !funcy.closure<(i32) -> i32>, (i8) -> i32
  return %0 : i32
}

// -----

func.func @bad_match(%p: !funcy.pack) -> i32 {
  // expected-error @+1 {{expected one tag per alternative}}
  %0 = funcy.match %p tags [0, 1] : i32 {
    %c = arith.constant 0 : i32
    funcy.yield %c : i32
  }
  return %0 : i32
}

// -----

func.func @bad_yield(%p: !funcy.pack) -> i32 {
  // expected-error @+1 {{yields 'i1' but expected 'i32'}}
  %0 = funcy.match %p tags [0] : i32 {
    %c = arith.constant true
    funcy.yield %c : i1
  }
  return %0 : i32
}

// -----

funcy.caf @c : i32 {
  %c = arith.constant 1 : i32
  funcy.yield %c : i32
}
func.func @bad_ref() -> i64 {
  // expected-error @+1 {{does not match CAF type}}
  %0 = funcy.caf_ref @c : i64
  return %0 : i64
}
