// Data constructors: pack operands, match block arguments, match result, yield.
// RUN: funcy-opt %s --funcy-tensor-abi | FileCheck %s

// Fields of different kinds: only the tensor changes.
// CHECK-LABEL: func.func @pack_mixed(
// CHECK: %[[S:.*]] = arith.addf {{.*}} : tensor<4xf32>
// CHECK: %[[P:.*]] = funcy.tensor_publish %[[S]]
// CHECK: funcy.pack 1(%{{.*}}, %[[P]], %{{.*}}) : (i32, !llvm.ptr, !funcy.pack) -> !funcy.pack
func.func @pack_mixed(%n: i32, %t: tensor<4xf32>, %tail: !funcy.pack) -> !funcy.pack {
  %0 = arith.addf %t, %t : tensor<4xf32>
  %1 = funcy.pack 1(%n, %0, %tail) : (i32, tensor<4xf32>, !funcy.pack) -> !funcy.pack
  return %1 : !funcy.pack
}

// CHECK-LABEL: func.func @pack_scalar(
// CHECK-NOT: funcy.tensor_
// CHECK: funcy.pack 0() : () -> !funcy.pack
func.func @pack_scalar() -> !funcy.pack {
  %0 = funcy.pack 0() : () -> !funcy.pack
  return %0 : !funcy.pack
}

// Tensor in the block arguments AND in the result. Alternative 0 yields a
// value from outside the region, alternative 1 computes a new one.
// CHECK-LABEL: func.func @match_tensor(
// CHECK: %[[M:.*]] = funcy.match %{{.*}} tags [0, 1] : !llvm.ptr
// CHECK: funcy.yield %{{.*}} : !llvm.ptr
// CHECK: ^bb0(%{{.*}}: i32, %[[F:.*]]: !llvm.ptr, %{{.*}}: !funcy.pack):
// CHECK: %[[V:.*]] = funcy.tensor_view %[[F]] : !llvm.ptr to tensor<4xf32>
// CHECK: %[[S:.*]] = arith.addf %[[V]], {{.*}} : tensor<4xf32>
// CHECK: %[[P:.*]] = funcy.tensor_publish %[[S]]
// CHECK: funcy.yield %[[P]] : !llvm.ptr
// CHECK: return %[[M]] : !llvm.ptr
func.func @match_tensor(%p: !funcy.pack, %d: tensor<4xf32>) -> tensor<4xf32> {
  %r = funcy.match %p tags [0, 1] : tensor<4xf32> {
    funcy.yield %d : tensor<4xf32>
  }, {
  ^bb0(%n: i32, %t: tensor<4xf32>, %tail: !funcy.pack):
    %0 = arith.addf %t, %d : tensor<4xf32>
    funcy.yield %0 : tensor<4xf32>
  }
  return %r : tensor<4xf32>
}

// Tensor ONLY in the block arguments: operands and results of the match look
// legal, so its regions have to be checked too.
// CHECK-LABEL: func.func @match_field_only(
// CHECK: funcy.match %{{.*}} tags [0] : f32
// CHECK: ^bb0(%[[F:.*]]: !llvm.ptr):
// CHECK: funcy.tensor_view %[[F]] : !llvm.ptr to tensor<4xf32>
// CHECK: funcy.yield %{{.*}} : f32
func.func @match_field_only(%p: !funcy.pack, %i: index) -> f32 {
  %r = funcy.match %p tags [0] : f32 {
  ^bb0(%t: tensor<4xf32>):
    %0 = tensor.extract %t[%i] : tensor<4xf32>
    funcy.yield %0 : f32
  }
  return %r : f32
}

// Match inside a match, with a closure field.
// CHECK-LABEL: func.func @match_nested(
// CHECK: funcy.match %{{.*}} tags [0] : !llvm.ptr
// CHECK: ^bb0(%{{.*}}: !funcy.closure<(!llvm.ptr) -> !llvm.ptr>, %{{.*}}: !funcy.pack):
// CHECK: funcy.match %{{.*}} tags [0] : !llvm.ptr
// CHECK: ^bb0(%{{.*}}: !llvm.ptr):
// CHECK: funcy.closure_app {{.*}} (!llvm.ptr) -> !llvm.ptr
func.func @match_nested(%p: !funcy.pack) -> tensor<4xf32> {
  %r = funcy.match %p tags [0] : tensor<4xf32> {
  ^bb0(%f: !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>, %q: !funcy.pack):
    %0 = funcy.match %q tags [0] : tensor<4xf32> {
    ^bb0(%t: tensor<4xf32>):
      %1 = funcy.closure_app %f(%t) : !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>, (tensor<4xf32>) -> tensor<4xf32>
      funcy.yield %1 : tensor<4xf32>
    }
    funcy.yield %0 : tensor<4xf32>
  }
  return %r : tensor<4xf32>
}
