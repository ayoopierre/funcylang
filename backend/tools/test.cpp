#include <cstdio>

#include "funcy/hir/AST.h"

int main(void){
    auto adder = funcy::hir::AST();

    int a{0};
    adder.addA(a);

    std::printf("A is %d\n", a);

    return 0;
}