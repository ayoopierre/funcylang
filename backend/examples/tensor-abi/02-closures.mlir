// Closures: captures, arguments, results, and the closure TYPE itself.
// RUN: funcy-opt %s --funcy-tensor-abi | FileCheck %s

func.func @add(%a: tensor<4xf32>, %b: tensor<4xf32>) -> tensor<4xf32> {
  %0 = arith.addf %a, %b : tensor<4xf32>
  return %0 : tensor<4xf32>
}
func.func @scale(%k: f32, %t: tensor<4xf32>) -> tensor<4xf32> {
  %0 = tensor.splat %k : tensor<4xf32>
  %1 = arith.mulf %t, %0 : tensor<4xf32>
  return %1 : tensor<4xf32>
}
func.func @inc(%x: f32) -> f32 {
  %c = arith.constant 1.0 : f32
  %0 = arith.addf %x, %c : f32
  return %0 : f32
}

// Tensor captured, tensor argument, tensor result.
// CHECK-LABEL: func.func @capture_tensor(
// CHECK: %[[K:.*]] = funcy.closure_create @add(%{{.*}}) : (!llvm.ptr) -> !funcy.closure<(!llvm.ptr) -> !llvm.ptr>
// CHECK: %[[R:.*]] = funcy.closure_app %[[K]](%{{.*}}) : {{.*}}<(!llvm.ptr) -> !llvm.ptr>, (!llvm.ptr) -> !llvm.ptr
// CHECK: return %[[R]] : !llvm.ptr
func.func @capture_tensor(%a: tensor<4xf32>) -> tensor<4xf32> {
  %k = funcy.closure_create @add(%a) : (tensor<4xf32>) -> !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>
  %r = funcy.closure_app %k(%a) : !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>, (tensor<4xf32>) -> tensor<4xf32>
  return %r : tensor<4xf32>
}

// The capture is a scalar: only the closure type mentions a tensor.
// CHECK-LABEL: func.func @capture_scalar(
// CHECK-SAME: f32) -> !funcy.closure<(!llvm.ptr) -> !llvm.ptr>
// CHECK: funcy.closure_create @scale(%{{.*}}) : (f32) -> !funcy.closure<(!llvm.ptr) -> !llvm.ptr>
func.func @capture_scalar(%k: f32) -> !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>> {
  %c = funcy.closure_create @scale(%k) : (f32) -> !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>
  return %c : !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>
}

func.func @at(%t: tensor<4xf32>, %i: index) -> f32 {
  %0 = tensor.extract %t[%i] : tensor<4xf32>
  return %0 : f32
}

// ONLY the capture is a tensor. The closure type lists the remaining arguments,
// so it does not mention the tensor: checking just the signature misses this.
// CHECK-LABEL: func.func @capture_only(
// CHECK: funcy.closure_create @at(%{{.*}}) : (!llvm.ptr) -> !funcy.closure<(index) -> f32>
func.func @capture_only(%t: tensor<4xf32>) -> !funcy.closure<(index) -> f32> {
  %k = funcy.closure_create @at(%t) : (tensor<4xf32>) -> !funcy.closure<(index) -> f32>
  return %k : !funcy.closure<(index) -> f32>
}

// Higher order: the function has no tensor of its own, only inside a closure type.
// CHECK-LABEL: func.func @forward(
// CHECK-SAME: !funcy.closure<(!llvm.ptr) -> !llvm.ptr>) -> !funcy.closure<(!llvm.ptr) -> !llvm.ptr>
func.func @forward(%f: !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>) -> !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>> {
  return %f : !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>
}

// Nested closure type: the conversion must be recursive.
// CHECK-LABEL: func.func @nested_type(
// CHECK-SAME: !funcy.closure<(!funcy.closure<(!llvm.ptr) -> !llvm.ptr>) -> f32>
// CHECK: funcy.closure_app {{.*}} : {{.*}}<(!funcy.closure<(!llvm.ptr) -> !llvm.ptr>) -> f32>, (!funcy.closure<(!llvm.ptr) -> !llvm.ptr>) -> f32
func.func @nested_type(
    %h: !funcy.closure<(!funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>) -> f32>,
    %f: !funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>) -> f32 {
  %r = funcy.closure_app %h(%f) : !funcy.closure<(!funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>) -> f32>, (!funcy.closure<(tensor<4xf32>) -> tensor<4xf32>>) -> f32
  return %r : f32
}

// Scalar closure, applied inside linalg.generic (what funcy.map becomes).
// The closure and the generic stay as they are; only the edges change.
// CHECK-LABEL: func.func @map_inc(
// CHECK: funcy.closure_create @inc() : () -> !funcy.closure<(f32) -> f32>
// CHECK: linalg.generic
// CHECK-SAME: tensor<4xf32>
// CHECK: funcy.closure_app {{.*}} : {{.*}}<(f32) -> f32>, (f32) -> f32
// CHECK: funcy.tensor_publish %{{.*}} : tensor<4xf32> to !llvm.ptr
func.func @map_inc(%t: tensor<4xf32>) -> tensor<4xf32> {
  %f = funcy.closure_create @inc() : () -> !funcy.closure<(f32) -> f32>
  %e = tensor.empty() : tensor<4xf32>
  %r = linalg.generic {
      indexing_maps = [affine_map<(i) -> (i)>, affine_map<(i) -> (i)>],
      iterator_types = ["parallel"]}
      ins(%t : tensor<4xf32>) outs(%e : tensor<4xf32>) {
  ^bb0(%x: f32, %o: f32):
    %y = funcy.closure_app %f(%x) : !funcy.closure<(f32) -> f32>, (f32) -> f32
    linalg.yield %y : f32
  } -> tensor<4xf32>
  return %r : tensor<4xf32>
}
