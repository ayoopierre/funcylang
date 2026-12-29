// Loops are NOT a boundary: they keep tensors, so that bufferization can reuse
// the buffer between iterations. No pass emits scf.for before this point yet;
// this guards the scf.yield trap: scf.yield also ends scf.for.
// RUN: funcy-opt %s --funcy-tensor-abi | FileCheck %s

// CHECK-LABEL: func.func @loop(
// CHECK: %[[R:.*]] = scf.for {{.*}} -> (tensor<4xf32>)
// CHECK: scf.yield %{{.*}} : tensor<4xf32>
// CHECK: %[[P:.*]] = funcy.tensor_publish %[[R]]
// CHECK: return %[[P]] : !llvm.ptr
func.func @loop(%t: tensor<4xf32>, %n: index) -> tensor<4xf32> {
  %c0 = arith.constant 0 : index
  %c1 = arith.constant 1 : index
  %r = scf.for %i = %c0 to %n step %c1 iter_args(%acc = %t) -> (tensor<4xf32>) {
    %0 = arith.addf %acc, %t : tensor<4xf32>
    scf.yield %0 : tensor<4xf32>
  }
  return %r : tensor<4xf32>
}

// An scf.if inside the loop: its yields convert, the loop's yield does not.
// CHECK-LABEL: func.func @if_in_loop(
// CHECK: scf.for {{.*}} -> (tensor<4xf32>)
// CHECK: %[[I:.*]] = scf.if %{{.*}} -> (!llvm.ptr)
// CHECK: scf.yield %{{.*}} : !llvm.ptr
// CHECK: scf.yield %{{.*}} : !llvm.ptr
// CHECK: %[[V:.*]] = funcy.tensor_view %[[I]] : !llvm.ptr to tensor<4xf32>
// CHECK: scf.yield %[[V]] : tensor<4xf32>
func.func @if_in_loop(%t: tensor<4xf32>, %n: index, %c: i1) -> tensor<4xf32> {
  %c0 = arith.constant 0 : index
  %c1 = arith.constant 1 : index
  %r = scf.for %i = %c0 to %n step %c1 iter_args(%acc = %t) -> (tensor<4xf32>) {
    %s = scf.if %c -> (tensor<4xf32>) {
      %0 = arith.addf %acc, %t : tensor<4xf32>
      scf.yield %0 : tensor<4xf32>
    } else {
      scf.yield %acc : tensor<4xf32>
    }
    scf.yield %s : tensor<4xf32>
  }
  return %r : tensor<4xf32>
}
