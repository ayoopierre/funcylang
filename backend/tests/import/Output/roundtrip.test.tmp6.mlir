module {
  func.func @ew(%arg0: tensor<2x3xf32> {funcy.usage = #funcy.usage<strict>}, %arg1: tensor<2x3xf32> {funcy.usage = #funcy.usage<strict>}) -> tensor<2x3xi1> {
    %0 = funcy.add %arg0, %arg1 : (tensor<2x3xf32>, tensor<2x3xf32>) -> tensor<2x3xf32>
    %1 = funcy.sub %arg0, %arg1 : (tensor<2x3xf32>, tensor<2x3xf32>) -> tensor<2x3xf32>
    %2 = funcy.hadamard_prod %0, %1 : (tensor<2x3xf32>, tensor<2x3xf32>) -> tensor<2x3xf32>
    %3 = funcy.div %arg0, %arg1 : (tensor<2x3xf32>, tensor<2x3xf32>) -> tensor<2x3xf32>
    %4 = funcy.gt %2, %3 : (tensor<2x3xf32>, tensor<2x3xf32>) -> tensor<2x3xi1>
    return %4 : tensor<2x3xi1>
  }
  func.func @mm(%arg0: tensor<2x3xf32> {funcy.usage = #funcy.usage<once>}, %arg1: tensor<3x4xf32> {funcy.usage = #funcy.usage<once>}) -> tensor<2x4xf32> {
    %0 = funcy.matmul %arg0, %arg1 : (tensor<2x3xf32>, tensor<3x4xf32>) -> tensor<2x4xf32>
    return %0 : tensor<2x4xf32>
  }
  func.func @dot(%arg0: tensor<3xf32> {funcy.usage = #funcy.usage<once>}, %arg1: tensor<3xf32> {funcy.usage = #funcy.usage<once>}) -> tensor<f32> {
    %0 = funcy.matmul %arg0, %arg1 : (tensor<3xf32>, tensor<3xf32>) -> tensor<f32>
    return %0 : tensor<f32>
  }
  func.func @tr(%arg0: tensor<2x3xf32> {funcy.usage = #funcy.usage<once>}) -> tensor<3x2xf32> {
    %0 = funcy.transpose %arg0 : (tensor<2x3xf32>) -> tensor<3x2xf32>
    return %0 : tensor<3x2xf32>
  }
  func.func @rs(%arg0: tensor<2x3xf32> {funcy.usage = #funcy.usage<once>}) -> tensor<6xf32> {
    %0 = funcy.reshape %arg0, [6] : (tensor<2x3xf32>) -> tensor<6xf32>
    return %0 : tensor<6xf32>
  }
  func.func @cv(%arg0: tensor<2x3xf32> {funcy.usage = #funcy.usage<once>}) -> tensor<2x3xf64> {
    %0 = funcy.cast %arg0, tensor<2x3xf64> : (tensor<2x3xf32>) -> tensor<2x3xf64>
    return %0 : tensor<2x3xf64>
  }
  func.func @sl(%arg0: tensor<4x4xf32> {funcy.usage = #funcy.usage<once>}, %arg1: i32 {funcy.usage = #funcy.usage<once>}, %arg2: i32 {funcy.usage = #funcy.usage<once>}) -> tensor<2x2xf32> {
    %0 = funcy.slice %arg0[%arg1, %arg2] : (tensor<4x4xf32>, i32, i32) -> tensor<2x2xf32>
    return %0 : tensor<2x2xf32>
  }
  func.func @square(%arg0: f32 {funcy.usage = #funcy.usage<strict>}) -> f32 {
    %0 = funcy.mul %arg0, %arg0 : (f32, f32) -> f32
    return %0 : f32
  }
  func.func @mapSq(%arg0: tensor<2x3xf32> {funcy.usage = #funcy.usage<once>}) -> tensor<2x3xf32> {
    %0 = funcy.closure_create @square() : () -> !funcy.closure<(f32) -> f32>
    %1 = funcy.map %0, %arg0 : (!funcy.closure<(f32) -> f32>, tensor<2x3xf32>) -> tensor<2x3xf32>
    return %1 : tensor<2x3xf32>
  }
  func.func @scale(%arg0: f32 {funcy.usage = #funcy.usage<once>}, %arg1: f32 {funcy.usage = #funcy.usage<once>}) -> f32 {
    %0 = funcy.mul %arg0, %arg1 : (f32, f32) -> f32
    return %0 : f32
  }
  func.func @mapScale(%arg0: f32 {funcy.usage = #funcy.usage<once>}, %arg1: tensor<2x3xf32> {funcy.usage = #funcy.usage<once>}) -> tensor<2x3xf32> {
    %0 = funcy.closure_create @scale(%arg0) : (f32) -> !funcy.closure<(f32) -> f32>
    %1 = funcy.map %0, %arg1 : (!funcy.closure<(f32) -> f32>, tensor<2x3xf32>) -> tensor<2x3xf32>
    return %1 : tensor<2x3xf32>
  }
  func.func @plus(%arg0: f32 {funcy.usage = #funcy.usage<once>}, %arg1: f32 {funcy.usage = #funcy.usage<once>}) -> f32 {
    %0 = funcy.add %arg0, %arg1 : (f32, f32) -> f32
    return %0 : f32
  }
  func.func @total(%arg0: f32 {funcy.usage = #funcy.usage<once>}, %arg1: tensor<2x3xf32> {funcy.usage = #funcy.usage<once>}) -> f32 {
    %0 = funcy.closure_create @plus() : () -> !funcy.closure<(f32, f32) -> f32>
    %1 = funcy.fold %0, %arg0, %arg1 : (!funcy.closure<(f32, f32) -> f32>, f32, tensor<2x3xf32>) -> f32
    return %1 : f32
  }
}

