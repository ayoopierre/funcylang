module {
  func.func @add(%arg0: i32 {funcy.usage = #funcy.usage<once>}, %arg1: i32 {funcy.usage = #funcy.usage<once>}) -> i32 {
    %0 = funcy.add %arg0, %arg1 : (i32, i32) -> i32
    return %0 : i32
  }
}

