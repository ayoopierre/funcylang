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

// -----

func.func @mul_tensor(%a: tensor<2xf32>) {
  // expected-error @+1 {{is scalar only}}
  %0 = funcy.mul %a, %a : (tensor<2xf32>, tensor<2xf32>) -> tensor<2xf32>
  return
}

// -----

func.func @matmul_contract(%a: tensor<2x3xf32>, %b: tensor<4x5xf32>) {
  // expected-error @+1 {{contracted dimensions differ: 3 vs 4}}
  %0 = funcy.matmul %a, %b : (tensor<2x3xf32>, tensor<4x5xf32>) -> tensor<2x5xf32>
  return
}

// -----

func.func @matmul_shape(%a: tensor<2x3xf32>, %b: tensor<3x5xf32>) {
  // expected-error @+1 {{result shape does not match}}
  %0 = funcy.matmul %a, %b : (tensor<2x3xf32>, tensor<3x5xf32>) -> tensor<5x2xf32>
  return
}

// -----

func.func @reshape_count(%a: tensor<2x3xf32>) {
  // expected-error @+1 {{element count mismatch: 6 vs 8}}
  %0 = funcy.reshape %a, [4, 2] : (tensor<2x3xf32>) -> tensor<4x2xf32>
  return
}

// -----

func.func @slice_offsets(%a: tensor<4x4xf32>, %i: i32) {
  // expected-error @+1 {{expects one offset per dimension}}
  %0 = funcy.slice %a[%i] : (tensor<4x4xf32>, i32) -> tensor<2x2xf32>
  return
}

// -----

func.func @slice_size(%a: tensor<4x4xf32>, %i: i32) {
  // expected-error @+1 {{slice size 5 exceeds dimension 4}}
  %0 = funcy.slice %a[%i, %i] : (tensor<4x4xf32>, i32, i32) -> tensor<5x2xf32>
  return
}

// -----

func.func @map_elem(%f: !funcy.closure<(i32) -> f32>, %t: tensor<4xf32>) {
  // expected-error @+1 {{does not match element type}}
  %0 = funcy.map %f, %t : (!funcy.closure<(i32) -> f32>, tensor<4xf32>) -> tensor<4xf32>
  return
}

// -----

func.func @fold_fn(%f: !funcy.closure<(f32) -> f32>, %z: f32, %t: tensor<4xf32>) {
  // expected-error @+1 {{function must have type '(f32, f32) -> f32'}}
  %0 = funcy.fold %f, %z, %t : (!funcy.closure<(f32) -> f32>, f32, tensor<4xf32>) -> f32
  return
}
