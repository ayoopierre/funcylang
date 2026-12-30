// Shapes and element types: buffer sizes, sizes and strides in the descriptor.
// RUN: funcy-opt %s --funcy-rt-prepare --funcy-to-rt --funcy-tensor-abi-lower | FileCheck %s

// Rank 0: one element, no sizes or strides. 8 bytes.
// CHECK-LABEL: func.func @rank0(
// CHECK: llvm.mlir.constant(8 : i64)
// CHECK: llvm.call @funcy_rt_alloc_tensor
// CHECK: builtin.unrealized_conversion_cast %{{.*}} : !llvm.struct<(ptr, ptr, i64)> to memref<f64>
func.func @rank0(%p: !llvm.ptr) -> !llvm.ptr {
  %t = funcy.tensor_view %p : !llvm.ptr to tensor<f64>
  %0 = arith.negf %t : tensor<f64>
  %r = funcy.tensor_publish %0 : tensor<f64> to !llvm.ptr
  return %r : !llvm.ptr
}

// Rank 2, row-major: sizes 2, 3 and strides 3, 1. 6 x i32 = 24 bytes.
// CHECK-LABEL: func.func @rank2(
// CHECK: llvm.mlir.constant(24 : i64)
// CHECK: llvm.call @funcy_rt_alloc_tensor
// CHECK: %[[N:.*]] = llvm.mlir.constant(2 : {{.*}}
// CHECK: llvm.insertvalue %[[N]], %{{.*}}[3, 0]
// CHECK: %[[S:.*]] = llvm.mlir.constant(3 : {{.*}}
// CHECK: llvm.insertvalue %[[S]], %{{.*}}[4, 0]
// CHECK: builtin.unrealized_conversion_cast {{.*}} to memref<2x3xi32>
func.func @rank2(%p: !llvm.ptr) -> !llvm.ptr {
  %t = funcy.tensor_view %p : !llvm.ptr to tensor<2x3xi32>
  %0 = arith.addi %t, %t : tensor<2x3xi32>
  %r = funcy.tensor_publish %0 : tensor<2x3xi32> to !llvm.ptr
  return %r : !llvm.ptr
}

// Booleans take one BYTE each in memory, not one bit.
// CHECK-LABEL: func.func @bools(
// CHECK: llvm.mlir.constant(10 : i64)
// CHECK: llvm.call @funcy_rt_alloc_tensor
// CHECK: to memref<10xi1>
func.func @bools(%p: !llvm.ptr) -> !llvm.ptr {
  %t = funcy.tensor_view %p : !llvm.ptr to tensor<10xf32>
  %0 = arith.cmpf ogt, %t, %t : tensor<10xf32>
  %r = funcy.tensor_publish %0 : tensor<10xi1> to !llvm.ptr
  return %r : !llvm.ptr
}
