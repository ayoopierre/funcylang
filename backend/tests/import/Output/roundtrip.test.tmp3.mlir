module {
  func.func @singleton(%arg0: i32 {funcy.usage = #funcy.usage<once>}) -> !funcy.pack {
    %0 = funcy.pack 0() : () -> !funcy.pack
    %1 = funcy.pack 1(%arg0, %0) : (i32, !funcy.pack) -> !funcy.pack
    return %1 : !funcy.pack
  }
  func.func @sum(%arg0: !funcy.pack {funcy.usage = #funcy.usage<once>}) -> i32 {
    %0 = funcy.match %arg0 tags [0, 1] : i32 {
      %c0_i32 = arith.constant 0 : i32
      funcy.yield %c0_i32 : i32
    }, {
    ^bb0(%arg1: i32, %arg2: !funcy.pack):
      %1 = func.call @sum(%arg2) : (!funcy.pack) -> i32
      %2 = funcy.add %arg1, %1 : (i32, i32) -> i32
      funcy.yield %2 : i32
    }
    return %0 : i32
  }
  func.func @head(%arg0: !funcy.pack {funcy.usage = #funcy.usage<once>}) -> i32 {
    %0 = funcy.match %arg0 tags [0, 1] : i32 {
      %1 = funcy.error : i32
      funcy.yield %1 : i32
    }, {
    ^bb0(%arg1: i32, %arg2: !funcy.pack):
      funcy.yield %arg1 : i32
    }
    return %0 : i32
  }
  func.func @isEmpty(%arg0: !funcy.pack {funcy.usage = #funcy.usage<once>}) -> i1 {
    %0 = funcy.match %arg0 tags [0, 1] : i1 {
      %true = arith.constant true
      funcy.yield %true : i1
    }, {
    ^bb0(%arg1: i32, %arg2: !funcy.pack):
      %false = arith.constant false
      funcy.yield %false : i1
    }
    return %0 : i1
  }
  funcy.caf @nums : !funcy.pack {
    %c1_i32 = arith.constant 1 : i32
    %c2_i32 = arith.constant 2 : i32
    %0 = funcy.pack 0() : () -> !funcy.pack
    %1 = funcy.pack 1(%c2_i32, %0) : (i32, !funcy.pack) -> !funcy.pack
    %2 = funcy.pack 1(%c1_i32, %1) : (i32, !funcy.pack) -> !funcy.pack
    funcy.yield %2 : !funcy.pack
  }
  funcy.caf @total : i32 {
    %0 = funcy.caf_ref @nums : !funcy.pack
    %1 = func.call @sum(%0) : (!funcy.pack) -> i32
    funcy.yield %1 : i32
  }
}

