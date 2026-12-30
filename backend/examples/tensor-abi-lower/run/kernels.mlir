// Compiled and called from host.c by run.sh. Written before funcy-tensor-abi,
// so this goes through both tensor passes.

func.func @t_axpy(%a: tensor<8xf32>, %b: tensor<8xf32>) -> tensor<8xf32> {
  %0 = arith.mulf %a, %b : tensor<8xf32>
  %1 = arith.addf %0, %b : tensor<8xf32>
  return %1 : tensor<8xf32>
}

func.func @t_id(%a: tensor<8xf32>) -> tensor<8xf32> {
  return %a : tensor<8xf32>
}

// Both results are used after each other: they must not share a buffer.
func.func @t_two(%a: tensor<8xf32>) -> !funcy.pack {
  %0 = arith.addf %a, %a : tensor<8xf32>
  %1 = arith.mulf %0, %a : tensor<8xf32>
  %2 = funcy.pack 0(%0, %1) : (tensor<8xf32>, tensor<8xf32>) -> !funcy.pack
  return %2 : !funcy.pack
}

// first - second, read back out of the pack
func.func @t_unpack(%p: !funcy.pack) -> tensor<8xf32> {
  %r = funcy.match %p tags [0] : tensor<8xf32> {
  ^bb0(%x: tensor<8xf32>, %y: tensor<8xf32>):
    %0 = arith.subf %x, %y : tensor<8xf32>
    funcy.yield %0 : tensor<8xf32>
  }
  return %r : tensor<8xf32>
}

// t * w^n; the base case returns its argument
func.func @t_repeat(%n: i32, %t: tensor<8xf32>, %w: tensor<8xf32>) -> tensor<8xf32> {
  %c0 = arith.constant 0 : i32
  %c1 = arith.constant 1 : i32
  %z = arith.cmpi eq, %n, %c0 : i32
  %r = scf.if %z -> (tensor<8xf32>) {
    scf.yield %t : tensor<8xf32>
  } else {
    %m = arith.subi %n, %c1 : i32
    %u = arith.mulf %t, %w : tensor<8xf32>
    %v = func.call @t_repeat(%m, %u, %w) : (i32, tensor<8xf32>, tensor<8xf32>) -> tensor<8xf32>
    scf.yield %v : tensor<8xf32>
  }
  return %r : tensor<8xf32>
}

// Partial application: the closure holds a tensor.
func.func @t_closure(%a: tensor<8xf32>, %b: tensor<8xf32>) -> tensor<8xf32> {
  %k = funcy.closure_create @t_axpy(%a) : (tensor<8xf32>) -> !funcy.closure<(tensor<8xf32>) -> tensor<8xf32>>
  %r = funcy.closure_app %k(%b) : !funcy.closure<(tensor<8xf32>) -> tensor<8xf32>>, (tensor<8xf32>) -> tensor<8xf32>
  return %r : tensor<8xf32>
}

funcy.caf @t_ones : tensor<8xf32> {
  %0 = arith.constant dense<1.0> : tensor<8xf32>
  funcy.yield %0 : tensor<8xf32>
}
func.func @t_caf(%a: tensor<8xf32>) -> tensor<8xf32> {
  %0 = funcy.caf_ref @t_ones : tensor<8xf32>
  %1 = arith.addf %a, %0 : tensor<8xf32>
  return %1 : tensor<8xf32>
}

func.func @t_matmul(%a: tensor<2x3xf32>, %b: tensor<3x2xf32>) -> tensor<2x2xf32> {
  %z = arith.constant 0.0 : f32
  %e = tensor.empty() : tensor<2x2xf32>
  %f = linalg.fill ins(%z : f32) outs(%e : tensor<2x2xf32>) -> tensor<2x2xf32>
  %m = linalg.matmul ins(%a, %b : tensor<2x3xf32>, tensor<3x2xf32>) outs(%f : tensor<2x2xf32>) -> tensor<2x2xf32>
  return %m : tensor<2x2xf32>
}

func.func @t_positive(%a: tensor<8xf32>) -> tensor<8xi1> {
  %z = arith.constant dense<0.0> : tensor<8xf32>
  %0 = arith.cmpf ogt, %a, %z : tensor<8xf32>
  return %0 : tensor<8xi1>
}
