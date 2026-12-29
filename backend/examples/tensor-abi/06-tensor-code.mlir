// Straight-line tensor code: everything BETWEEN the edges must stay on tensors.
// RUN: funcy-opt %s --funcy-tensor-abi | FileCheck %s

// CHECK-LABEL: func.func @matmul_add(
// CHECK-SAME: !llvm.ptr, %{{.*}}: !llvm.ptr, %{{.*}}: !llvm.ptr) -> !llvm.ptr
// CHECK: %[[F:.*]] = linalg.fill {{.*}} -> tensor<2x4xf32>
// CHECK: %[[M:.*]] = linalg.matmul ins({{.*}} : tensor<2x3xf32>, tensor<3x4xf32>) outs(%[[F]] : tensor<2x4xf32>)
// CHECK: %[[S:.*]] = arith.addf %[[M]], {{.*}} : tensor<2x4xf32>
// CHECK: funcy.tensor_publish %[[S]] : tensor<2x4xf32> to !llvm.ptr
func.func @matmul_add(%a: tensor<2x3xf32>, %b: tensor<3x4xf32>, %c: tensor<2x4xf32>) -> tensor<2x4xf32> {
  %z = arith.constant 0.0 : f32
  %e = tensor.empty() : tensor<2x4xf32>
  %f = linalg.fill ins(%z : f32) outs(%e : tensor<2x4xf32>) -> tensor<2x4xf32>
  %m = linalg.matmul ins(%a, %b : tensor<2x3xf32>, tensor<3x4xf32>) outs(%f : tensor<2x4xf32>) -> tensor<2x4xf32>
  %r = arith.addf %m, %c : tensor<2x4xf32>
  return %r : tensor<2x4xf32>
}

// Shape changes: view and publish carry different tensor types.
// CHECK-LABEL: func.func @shapes(
// CHECK: funcy.tensor_view %{{.*}} : !llvm.ptr to tensor<2x3xf32>
// CHECK: linalg.transpose
// CHECK: tensor.collapse_shape
// CHECK: funcy.tensor_publish %{{.*}} : tensor<6xf32> to !llvm.ptr
func.func @shapes(%a: tensor<2x3xf32>) -> tensor<6xf32> {
  %e = tensor.empty() : tensor<3x2xf32>
  %t = linalg.transpose ins(%a : tensor<2x3xf32>) outs(%e : tensor<3x2xf32>) permutation = [1, 0]
  %r = tensor.collapse_shape %t [[0, 1]] : tensor<3x2xf32> into tensor<6xf32>
  return %r : tensor<6xf32>
}

// A slice is published as a tensor of its own.
// CHECK-LABEL: func.func @slice(
// CHECK: cf.assert
// CHECK: %[[S:.*]] = tensor.extract_slice {{.*}} : tensor<4x4xf32> to tensor<2x2xf32>
// CHECK: funcy.tensor_publish %[[S]] : tensor<2x2xf32> to !llvm.ptr
func.func @slice(%t: tensor<4x4xf32>, %i: i32) -> tensor<2x2xf32> {
  %c0 = arith.constant 0 : index
  %c3 = arith.constant 3 : index
  %k = arith.index_cast %i : i32 to index
  %lo = arith.cmpi sge, %k, %c0 : index
  %hi = arith.cmpi slt, %k, %c3 : index
  %ok = arith.andi %lo, %hi : i1
  cf.assert %ok, "slice out of bounds"
  %r = tensor.extract_slice %t[%k, %k] [2, 2] [1, 1] : tensor<4x4xf32> to tensor<2x2xf32>
  return %r : tensor<2x2xf32>
}

// Reduction to a scalar (what funcy.fold becomes): no publish at all.
// CHECK-LABEL: func.func @sum(
// CHECK-SAME: !llvm.ptr) -> f32
// CHECK-NOT: funcy.tensor_publish
// CHECK: linalg.reduce
// CHECK-NOT: funcy.tensor_publish
// CHECK: return %{{.*}} : f32
func.func @sum(%t: tensor<2x3xf32>) -> f32 {
  %z = arith.constant 0.0 : f32
  %i = tensor.from_elements %z : tensor<f32>
  %s = linalg.reduce ins(%t : tensor<2x3xf32>) outs(%i : tensor<f32>) dimensions = [0, 1]
    (%x: f32, %acc: f32) {
      %0 = arith.addf %x, %acc : f32
      linalg.yield %0 : f32
    }
  %r = tensor.extract %s[] : tensor<f32>
  return %r : f32
}

// One tensor that leaves twice, and is also used in between.
// CHECK-LABEL: func.func @used_twice(
// CHECK: %[[S:.*]] = arith.addf {{.*}} : tensor<4xf32>
// CHECK: funcy.tensor_publish %[[S]]
// CHECK: funcy.pack 0(%{{.*}}, %{{.*}}) : (!llvm.ptr, !llvm.ptr) -> !funcy.pack
func.func @used_twice(%t: tensor<4xf32>) -> !funcy.pack {
  %0 = arith.addf %t, %t : tensor<4xf32>
  %1 = arith.mulf %0, %t : tensor<4xf32>
  %2 = funcy.pack 0(%0, %1) : (tensor<4xf32>, tensor<4xf32>) -> !funcy.pack
  %3 = funcy.pack 1(%0, %2) : (tensor<4xf32>, !funcy.pack) -> !funcy.pack
  return %3 : !funcy.pack
}
