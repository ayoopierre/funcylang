module {
  func.func @arith(%arg0: i32 {funcy.usage = #funcy.usage<strict>}, %arg1: i32 {funcy.usage = #funcy.usage<strict>}) -> i32 {
    %0 = funcy.add %arg0, %arg1 : (i32, i32) -> i32
    %1 = funcy.sub %arg0, %arg1 : (i32, i32) -> i32
    %2 = funcy.min %0, %1 : (i32, i32) -> i32
    %3 = funcy.mul %arg0, %arg1 : (i32, i32) -> i32
    %4 = funcy.div %3, %arg1 : (i32, i32) -> i32
    %5 = funcy.rem %4, %arg0 : (i32, i32) -> i32
    %6 = funcy.neg %5 : (i32) -> i32
    %7 = funcy.max %2, %6 : (i32, i32) -> i32
    return %7 : i32
  }
  func.func @farith(%arg0: f64 {funcy.usage = #funcy.usage<strict>}, %arg1: f64 {funcy.usage = #funcy.usage<strict>}) -> f64 {
    %0 = funcy.add %arg0, %arg1 : (f64, f64) -> f64
    %1 = funcy.sub %arg0, %arg1 : (f64, f64) -> f64
    %2 = funcy.mul %0, %1 : (f64, f64) -> f64
    %3 = funcy.min %arg0, %arg1 : (f64, f64) -> f64
    %4 = funcy.max %arg0, %3 : (f64, f64) -> f64
    %5 = funcy.neg %4 : (f64) -> f64
    %6 = funcy.div %2, %5 : (f64, f64) -> f64
    return %6 : f64
  }
  func.func @cmp(%arg0: i32 {funcy.usage = #funcy.usage<strict>}, %arg1: i32 {funcy.usage = #funcy.usage<strict>}) -> i1 {
    %0 = funcy.lt %arg0, %arg1 : (i32, i32) -> i1
    %1 = funcy.le %arg0, %arg1 : (i32, i32) -> i1
    %2 = funcy.and %0, %1 : (i1, i1) -> i1
    %3 = funcy.gt %arg0, %arg1 : (i32, i32) -> i1
    %4 = funcy.ge %arg0, %arg1 : (i32, i32) -> i1
    %5 = funcy.ne %arg0, %arg1 : (i32, i32) -> i1
    %6 = funcy.and %4, %5 : (i1, i1) -> i1
    %7 = funcy.and %3, %6 : (i1, i1) -> i1
    %8 = funcy.not %7 : (i1) -> i1
    %9 = funcy.or %2, %8 : (i1, i1) -> i1
    return %9 : i1
  }
  func.func @sameChar(%arg0: i8 {funcy.usage = #funcy.usage<once>}, %arg1: i8 {funcy.usage = #funcy.usage<once>}) -> i1 {
    %0 = funcy.eq %arg0, %arg1 : (i8, i8) -> i1
    return %0 : i1
  }
  func.func @toF64(%arg0: i32 {funcy.usage = #funcy.usage<once>}) -> f64 {
    %0 = funcy.cast %arg0, f64 : (i32) -> f64
    return %0 : f64
  }
}

