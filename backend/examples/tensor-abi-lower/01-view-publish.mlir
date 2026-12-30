// What the two ops become. Everything else in the function keeps its tensors.
// RUN: funcy-opt %s --funcy-rt-prepare --funcy-to-rt --funcy-tensor-abi-lower | FileCheck %s

// The runtime function is declared by funcy-rt-prepare.
// CHECK-DAG: llvm.func @funcy_rt_alloc_tensor(i64) -> (!llvm.ptr {llvm.noalias})

// View only: descriptor struct -> memref -> tensor. Never "writable".
// CHECK-LABEL: func.func @view(
// CHECK-SAME: %[[P:.*]]: !llvm.ptr, %{{.*}}: index) -> f32
// CHECK: llvm.insertvalue %[[P]], %{{.*}}[0]
// CHECK: llvm.insertvalue %[[P]], %{{.*}}[1]
// CHECK: %[[M:.*]] = builtin.unrealized_conversion_cast %{{.*}} : !llvm.struct<{{.*}}> to memref<4xf32>
// CHECK: %[[T:.*]] = bufferization.to_tensor %[[M]] restrict : memref<4xf32> to tensor<4xf32>
// CHECK: tensor.extract %[[T]]
func.func @view(%p: !llvm.ptr, %i: index) -> f32 {
  %t = funcy.tensor_view %p : !llvm.ptr to tensor<4xf32>
  %x = tensor.extract %t[%i] : tensor<4xf32>
  return %x : f32
}

// Publish: the allocation comes BEFORE the computation that fills the buffer,
// the materialize stays where the publish was, and the pointer is returned.
// 4 x f32 = 16 bytes.
// CHECK-LABEL: func.func @publish(
// CHECK: %[[S:.*]] = llvm.mlir.constant(16 : i64) : i64
// CHECK: %[[P:.*]] = llvm.call @funcy_rt_alloc_tensor(%[[S]]) : (i64) -> !llvm.ptr
// CHECK: %[[M:.*]] = builtin.unrealized_conversion_cast %{{.*}} : !llvm.struct<{{.*}}> to memref<4xf32>
// CHECK: %[[V:.*]] = arith.addf %{{.*}} : tensor<4xf32>
// CHECK: bufferization.materialize_in_destination %[[V]] in restrict writable %[[M]] : (tensor<4xf32>, memref<4xf32>) -> ()
// CHECK: return %[[P]] : !llvm.ptr
func.func @publish(%p: !llvm.ptr) -> !llvm.ptr {
  %t = funcy.tensor_view %p : !llvm.ptr to tensor<4xf32>
  %0 = arith.addf %t, %t : tensor<4xf32>
  %r = funcy.tensor_publish %0 : tensor<4xf32> to !llvm.ptr
  return %r : !llvm.ptr
}

// Two results: two allocations, never a shared buffer.
// CHECK-LABEL: func.func @two(
// CHECK-COUNT-2: llvm.call @funcy_rt_alloc_tensor
// CHECK-COUNT-2: bufferization.materialize_in_destination
func.func @two(%p: !llvm.ptr) -> (!llvm.ptr, !llvm.ptr) {
  %t = funcy.tensor_view %p : !llvm.ptr to tensor<4xf32>
  %0 = arith.addf %t, %t : tensor<4xf32>
  %1 = arith.mulf %0, %t : tensor<4xf32>
  %r0 = funcy.tensor_publish %0 : tensor<4xf32> to !llvm.ptr
  %r1 = funcy.tensor_publish %1 : tensor<4xf32> to !llvm.ptr
  return %r0, %r1 : !llvm.ptr, !llvm.ptr
}

// Inside a branch: allocated at the start of THAT block, not of the function.
// The other branch must not pay for it.
// CHECK-LABEL: func.func @branch(
// CHECK-NOT: funcy_rt_alloc_tensor
// CHECK: scf.if
// CHECK: llvm.call @funcy_rt_alloc_tensor
// CHECK: arith.addf
// CHECK: bufferization.materialize_in_destination
// CHECK: } else {
// CHECK-NOT: funcy_rt_alloc_tensor
// CHECK: return
func.func @branch(%c: i1, %p: !llvm.ptr) -> !llvm.ptr {
  %r = scf.if %c -> (!llvm.ptr) {
    %t = funcy.tensor_view %p : !llvm.ptr to tensor<4xf32>
    %0 = arith.addf %t, %t : tensor<4xf32>
    %q = funcy.tensor_publish %0 : tensor<4xf32> to !llvm.ptr
    scf.yield %q : !llvm.ptr
  } else {
    scf.yield %p : !llvm.ptr
  }
  return %r : !llvm.ptr
}

// CHECK-NOT: funcy.tensor_
