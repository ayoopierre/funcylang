module {
  func.func @add(%arg0: i32 {funcy.usage = #funcy.usage<once>}, %arg1: i32 {funcy.usage = #funcy.usage<once>}) -> i32 {
    %0 = funcy.add %arg0, %arg1 : (i32, i32) -> i32
    return %0 : i32
  }
  func.func @twice(%arg0: !funcy.closure<(i32) -> i32> {funcy.usage = #funcy.usage<strict>}, %arg1: i32 {funcy.usage = #funcy.usage<once>}) -> i32 {
    %0 = funcy.closure_app %arg0(%arg1) : <(i32) -> i32>, (i32) -> i32
    %1 = funcy.closure_app %arg0(%0) : <(i32) -> i32>, (i32) -> i32
    return %1 : i32
  }
  funcy.caf @inc : !funcy.closure<(i32) -> i32> {
    %c1_i32 = arith.constant 1 : i32
    %0 = funcy.closure_create @add(%c1_i32) : (i32) -> !funcy.closure<(i32) -> i32>
    funcy.yield %0 : !funcy.closure<(i32) -> i32>
  }
  funcy.caf @addTwo : !funcy.closure<(i32) -> i32> {
    %0 = funcy.caf_ref @inc : !funcy.closure<(i32) -> i32>
    %1 = funcy.closure_create @twice(%0) : (!funcy.closure<(i32) -> i32>) -> !funcy.closure<(i32) -> i32>
    funcy.yield %1 : !funcy.closure<(i32) -> i32>
  }
  funcy.caf @result : i32 {
    %0 = funcy.caf_ref @inc : !funcy.closure<(i32) -> i32>
    %c1_i32 = arith.constant 1 : i32
    %1 = func.call @twice(%0, %c1_i32) {funcy.usage = #funcy.usage<strict>} : (!funcy.closure<(i32) -> i32>, i32) -> i32
    %2 = func.call @add(%1, %1) : (i32, i32) -> i32
    funcy.yield %2 : i32
  }
}

