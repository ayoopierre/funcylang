// scf.if with scf.yield, and funcy.error.
// RUN: funcy-opt %s --funcy-tensor-abi | FileCheck %s

// One branch computes, the other passes an existing tensor through.
// CHECK-LABEL: func.func @if_tensor(
// CHECK: %[[R:.*]] = scf.if %{{.*}} -> (!llvm.ptr) {
// CHECK: %[[S:.*]] = arith.addf {{.*}} : tensor<4xf32>
// CHECK: %[[P:.*]] = funcy.tensor_publish %[[S]]
// CHECK: scf.yield %[[P]] : !llvm.ptr
// CHECK: } else {
// CHECK: scf.yield %{{.*}} : !llvm.ptr
// CHECK: return %[[R]] : !llvm.ptr
func.func @if_tensor(%c: i1, %t: tensor<4xf32>) -> tensor<4xf32> {
  %r = scf.if %c -> (tensor<4xf32>) {
    %0 = arith.addf %t, %t : tensor<4xf32>
    scf.yield %0 : tensor<4xf32>
  } else {
    scf.yield %t : tensor<4xf32>
  }
  return %r : tensor<4xf32>
}

// Scalar result, tensor used inside: the scf.if keeps its type.
// CHECK-LABEL: func.func @if_scalar(
// CHECK: scf.if %{{.*}} -> (f32)
// CHECK: scf.yield %{{.*}} : f32
func.func @if_scalar(%c: i1, %t: tensor<4xf32>, %i: index, %d: f32) -> f32 {
  %r = scf.if %c -> (f32) {
    %0 = tensor.extract %t[%i] : tensor<4xf32>
    scf.yield %0 : f32
  } else {
    scf.yield %d : f32
  }
  return %r : f32
}

// Recursion on a tensor: call and nested scf.if together. The accumulator
// crosses the call as a pointer.
// CHECK-LABEL: func.func @repeat(
// CHECK-SAME: i32, %{{.*}}: !llvm.ptr) -> !llvm.ptr
// CHECK: scf.if %{{.*}} -> (!llvm.ptr)
func.func @repeat(%n: i32, %t: tensor<4xf32>) -> tensor<4xf32> {
  %c0 = arith.constant 0 : i32
  %c1 = arith.constant 1 : i32
  %z = arith.cmpi eq, %n, %c0 : i32
  %r = scf.if %z -> (tensor<4xf32>) {
    scf.yield %t : tensor<4xf32>
  } else {
    %neg = arith.cmpi slt, %n, %c0 : i32
    %s = scf.if %neg -> (tensor<4xf32>) {
      // CHECK: %[[E:.*]] = funcy.error : !llvm.ptr
      // CHECK: scf.yield %[[E]] : !llvm.ptr
      %e = funcy.error : tensor<4xf32>
      scf.yield %e : tensor<4xf32>
    } else {
      %m = arith.subi %n, %c1 : i32
      %u = arith.mulf %t, %t : tensor<4xf32>
      // CHECK: call @repeat(%{{.*}}, %{{.*}}) : (i32, !llvm.ptr) -> !llvm.ptr
      %v = func.call @repeat(%m, %u) : (i32, tensor<4xf32>) -> tensor<4xf32>
      scf.yield %v : tensor<4xf32>
    }
    scf.yield %s : tensor<4xf32>
  }
  return %r : tensor<4xf32>
}
