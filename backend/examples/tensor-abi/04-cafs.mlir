// CAFs: the type is an ATTRIBUTE of funcy.caf, so no operand or result shows it.
// RUN: funcy-opt %s --funcy-tensor-abi | FileCheck %s

// CHECK-LABEL: funcy.caf @weights : !llvm.ptr
// CHECK: %[[C:.*]] = arith.constant dense<{{.*}}> : tensor<2x2xf32>
// CHECK: %[[P:.*]] = funcy.tensor_publish %[[C]]
// CHECK: funcy.yield %[[P]] : !llvm.ptr
funcy.caf @weights : tensor<2x2xf32> {
  %0 = arith.constant dense<[[1.0, 2.0], [3.0, 4.0]]> : tensor<2x2xf32>
  funcy.yield %0 : tensor<2x2xf32>
}

// A CAF that reads another CAF.
// CHECK-LABEL: funcy.caf @doubled : !llvm.ptr
// CHECK: %[[R:.*]] = funcy.caf_ref @weights : !llvm.ptr
// CHECK: funcy.tensor_view %[[R]] : !llvm.ptr to tensor<2x2xf32>
funcy.caf @doubled : tensor<2x2xf32> {
  %0 = funcy.caf_ref @weights : tensor<2x2xf32>
  %1 = arith.addf %0, %0 : tensor<2x2xf32>
  funcy.yield %1 : tensor<2x2xf32>
}

// Scalar CAF: unchanged.
// CHECK-LABEL: funcy.caf @answer : i32
// CHECK-NOT: funcy.tensor_
// CHECK: funcy.yield %{{.*}} : i32
funcy.caf @answer : i32 {
  %0 = arith.constant 42 : i32
  funcy.yield %0 : i32
}

// CHECK-LABEL: func.func @neg(
func.func @neg(%t: tensor<2x2xf32>) -> tensor<2x2xf32> {
  %0 = arith.negf %t : tensor<2x2xf32>
  return %0 : tensor<2x2xf32>
}

// A top-level function value: the tensor is inside the attribute's closure type.
// CHECK-LABEL: funcy.caf @fn : !funcy.closure<(!llvm.ptr) -> !llvm.ptr>
// CHECK: funcy.yield %{{.*}} : !funcy.closure<(!llvm.ptr) -> !llvm.ptr>
funcy.caf @fn : !funcy.closure<(tensor<2x2xf32>) -> tensor<2x2xf32>> {
  %0 = funcy.closure_create @neg() : () -> !funcy.closure<(tensor<2x2xf32>) -> tensor<2x2xf32>>
  funcy.yield %0 : !funcy.closure<(tensor<2x2xf32>) -> tensor<2x2xf32>>
}

// Reference returned directly: no view, no publish.
// CHECK-LABEL: func.func @get(
// CHECK-NOT: funcy.tensor_
// CHECK: %[[R:.*]] = funcy.caf_ref @doubled : !llvm.ptr
// CHECK-NOT: funcy.tensor_
// CHECK: return %[[R]] : !llvm.ptr
func.func @get() -> tensor<2x2xf32> {
  %0 = funcy.caf_ref @doubled : tensor<2x2xf32>
  return %0 : tensor<2x2xf32>
}
