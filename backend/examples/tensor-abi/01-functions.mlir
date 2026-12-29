// Functions: signature, entry block, call, return.
// RUN: funcy-opt %s --funcy-tensor-abi | FileCheck %s

// No tensors: must come out unchanged.
// CHECK-LABEL: func.func @scalars(
// CHECK-SAME: %{{.*}}: i32, %{{.*}}: f64, %{{.*}}: i1, %{{.*}}: i8) -> i32
// CHECK-NOT: funcy.tensor_
func.func @scalars(%a: i32, %x: f64, %b: i1, %c: i8) -> i32 {
  %0 = arith.addi %a, %a : i32
  %1 = arith.fptosi %x : f64 to i32
  %2 = arith.muli %0, %1 : i32
  return %2 : i32
}

// A pointer that is already a pointer is not a tensor.
// CHECK-LABEL: func.func @raw_pointer(
// CHECK-NOT: funcy.tensor_
// CHECK: return %{{.*}} : !llvm.ptr
func.func @raw_pointer(%p: !llvm.ptr) -> !llvm.ptr {
  return %p : !llvm.ptr
}

// Non-tensor funcy types pass through as well.
// CHECK-LABEL: func.func @opaque(
// CHECK-SAME: !funcy.pack, %{{.*}}: !funcy.world, %{{.*}}: !funcy.unit) -> !funcy.pack
// CHECK-NOT: funcy.tensor_
func.func @opaque(%p: !funcy.pack, %w: !funcy.world, %u: !funcy.unit) -> !funcy.pack {
  return %p : !funcy.pack
}

// Pass-through: the pointer is returned as is, nothing is copied.
// CHECK-LABEL: func.func @id(
// CHECK-SAME: %[[P:.*]]: !llvm.ptr) -> !llvm.ptr
// CHECK-NOT: funcy.tensor_
// CHECK: return %[[P]] : !llvm.ptr
func.func @id(%t: tensor<4xf32>) -> tensor<4xf32> {
  return %t : tensor<4xf32>
}

// The basic shape: view, compute, publish.
// CHECK-LABEL: func.func @axpy(
// CHECK-SAME: %{{.*}}: !llvm.ptr, %{{.*}}: !llvm.ptr) -> !llvm.ptr
// CHECK-DAG: funcy.tensor_view %{{.*}} : !llvm.ptr to tensor<2x3xf32>
// CHECK-DAG: funcy.tensor_view %{{.*}} : !llvm.ptr to tensor<2x3xf32>
// CHECK: %[[M:.*]] = arith.mulf {{.*}} : tensor<2x3xf32>
// CHECK-NEXT: %[[S:.*]] = arith.addf %[[M]], {{.*}} : tensor<2x3xf32>
// CHECK: %[[R:.*]] = funcy.tensor_publish %[[S]] : tensor<2x3xf32> to !llvm.ptr
// CHECK: return %[[R]] : !llvm.ptr
func.func @axpy(%a: tensor<2x3xf32>, %b: tensor<2x3xf32>) -> tensor<2x3xf32> {
  %0 = arith.mulf %a, %b : tensor<2x3xf32>
  %1 = arith.addf %0, %b : tensor<2x3xf32>
  return %1 : tensor<2x3xf32>
}

// Tensor only in the ARGUMENTS (checking just the results misses this).
// CHECK-LABEL: func.func @tensor_in(
// CHECK-SAME: !llvm.ptr, %{{.*}}: index) -> f32
// CHECK: funcy.tensor_view
// CHECK-NOT: funcy.tensor_publish
// CHECK: return %{{.*}} : f32
func.func @tensor_in(%t: tensor<4xf32>, %i: index) -> f32 {
  %0 = tensor.extract %t[%i] : tensor<4xf32>
  return %0 : f32
}

// Tensor only in the RESULT.
// CHECK-LABEL: func.func @tensor_out(
// CHECK-SAME: ) -> !llvm.ptr
// CHECK-NOT: funcy.tensor_view
// CHECK: funcy.tensor_publish %{{.*}} : tensor<2x2xi32> to !llvm.ptr
func.func @tensor_out() -> tensor<2x2xi32> {
  %0 = arith.constant dense<[[1, 2], [3, 4]]> : tensor<2x2xi32>
  return %0 : tensor<2x2xi32>
}

// Rank 0 is a tensor too, and so is a tensor of i1.
// CHECK-LABEL: func.func @rank0_and_bool(
// CHECK-SAME: !llvm.ptr, %{{.*}}: !llvm.ptr) -> !llvm.ptr
// CHECK-DAG: funcy.tensor_view %{{.*}} : !llvm.ptr to tensor<f64>
// CHECK: funcy.tensor_publish %{{.*}} : tensor<i1> to !llvm.ptr
func.func @rank0_and_bool(%a: tensor<f64>, %b: tensor<f64>) -> tensor<i1> {
  %0 = arith.cmpf olt, %a, %b : tensor<f64>
  return %0 : tensor<i1>
}

// Two calls in a row: the pointer returned by the first goes to the second.
// CHECK-LABEL: func.func @call_chain(
// CHECK: %[[A:.*]] = call @id23(%{{.*}}) : (!llvm.ptr) -> !llvm.ptr
// CHECK: %[[B:.*]] = call @axpy(%[[A]], %{{.*}}) : (!llvm.ptr, !llvm.ptr) -> !llvm.ptr
// CHECK: return %[[B]] : !llvm.ptr
func.func @call_chain(%t: tensor<2x3xf32>) -> tensor<2x3xf32> {
  %0 = func.call @id23(%t) : (tensor<2x3xf32>) -> tensor<2x3xf32>
  %1 = func.call @axpy(%0, %t) : (tensor<2x3xf32>, tensor<2x3xf32>) -> tensor<2x3xf32>
  return %1 : tensor<2x3xf32>
}

// Call mixed with straight-line code, and a call without any tensor.
// CHECK-LABEL: func.func @call_mixed(
// CHECK: %[[S:.*]] = arith.addf {{.*}} : tensor<4xf32>
// CHECK: %[[P:.*]] = funcy.tensor_publish %[[S]]
// CHECK: %[[C:.*]] = call @id(%[[P]]) : (!llvm.ptr) -> !llvm.ptr
// CHECK: %[[V:.*]] = funcy.tensor_view %[[C]] : !llvm.ptr to tensor<4xf32>
// CHECK: arith.mulf %[[V]], %{{.*}} : tensor<4xf32>
// CHECK: call @scalars({{.*}}) : (i32, f64, i1, i8) -> i32
func.func @call_mixed(%t: tensor<4xf32>, %a: i32, %x: f64, %b: i1, %c: i8) -> tensor<4xf32> {
  %0 = arith.addf %t, %t : tensor<4xf32>
  %1 = func.call @id(%0) : (tensor<4xf32>) -> tensor<4xf32>
  %2 = arith.mulf %1, %0 : tensor<4xf32>
  %3 = func.call @scalars(%a, %x, %b, %c) : (i32, f64, i1, i8) -> i32
  return %2 : tensor<4xf32>
}

func.func @id23(%t: tensor<2x3xf32>) -> tensor<2x3xf32> {
  return %t : tensor<2x3xf32>
}
