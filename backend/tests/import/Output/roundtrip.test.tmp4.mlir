module {
  func.func @safeDiv(%arg0: i32 {funcy.usage = #funcy.usage<maybe>}, %arg1: i32 {funcy.usage = #funcy.usage<strict>}) -> i32 {
    %c0_i32 = arith.constant 0 : i32
    %0 = funcy.eq %arg1, %c0_i32 : (i32, i32) -> i1
    %1 = scf.if %0 -> (i32) {
      %2 = funcy.error : i32
      scf.yield %2 : i32
    } else {
      %2 = funcy.div %arg0, %arg1 : (i32, i32) -> i32
      scf.yield %2 : i32
    }
    return %1 : i32
  }
  func.func @assertZero(%arg0: i32 {funcy.usage = #funcy.usage<once>}) -> !funcy.unit {
    %c0_i32 = arith.constant 0 : i32
    %0 = funcy.eq %arg0, %c0_i32 : (i32, i32) -> i1
    %1 = scf.if %0 -> (!funcy.unit) {
      %2 = funcy.unit
      scf.yield %2 : !funcy.unit
    } else {
      %2 = funcy.error : !funcy.unit
      scf.yield %2 : !funcy.unit
    }
    return %1 : !funcy.unit
  }
  func.func @isZeroChar(%arg0: i8 {funcy.usage = #funcy.usage<once>}) -> i1 {
    %c48_i8 = arith.constant 48 : i8
    %0 = funcy.eq %arg0, %c48_i8 : (i8, i8) -> i1
    return %0 : i1
  }
  func.func @mainImpl(%arg0: !funcy.world {funcy.usage = #funcy.usage<once>}) -> !funcy.world {
    %c48_i8 = arith.constant 48 : i8
    %0 = call @isZeroChar(%c48_i8) : (i8) -> i1
    %1 = scf.if %0 -> (!funcy.world) {
      %c49_i8 = arith.constant 49 : i8
      %2 = funcy.putchar %arg0, %c49_i8
      scf.yield %2 : !funcy.world
    } else {
      %c48_i8_0 = arith.constant 48 : i8
      %2 = funcy.putchar %arg0, %c48_i8_0
      scf.yield %2 : !funcy.world
    }
    return %1 : !funcy.world
  }
  func.func @_lang_start() -> !funcy.world {
    %0 = funcy.caf_ref @main : !funcy.closure<(!funcy.world) -> !funcy.world>
    %1 = funcy.world
    %2 = funcy.closure_app %0(%1) : <(!funcy.world) -> !funcy.world>, (!funcy.world) -> !funcy.world
    return %2 : !funcy.world
  }
  funcy.caf @main : !funcy.closure<(!funcy.world) -> !funcy.world> {
    %0 = funcy.closure_create @mainImpl() : () -> !funcy.closure<(!funcy.world) -> !funcy.world>
    funcy.yield %0 : !funcy.closure<(!funcy.world) -> !funcy.world>
  }
}

