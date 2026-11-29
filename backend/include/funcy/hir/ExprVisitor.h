#pragma once

#include <funcy/hir/AST.h>
#include <llvm/Support/ErrorHandling.h>

namespace funcy::hir {

template <typename Derived, typename RetT = void> class ExprVisitor {
public:
  RetT visit(const Expr &e) {
    switch (e.getKind()) {

#define HIR_EXPR(K, C)                                                         \
  case Expr::Kind::K:                                                          \
    return self().visit(static_cast<const C &>(e));
#include <funcy/hir/hirExprs.h>

    case Expr::Kind::FuncDef:
    case Expr::Kind::CafDef:
      /* Func/Caf definition not really a expression */
      break;
    }

    llvm_unreachable("visit called on non expr node");
  }

#define HIR_EXPR(K, C)                                                         \
  RetT visit##K(const C &e) { return self().visitExpr(e); }
#include <funcy/hir/hirExprs.h>

  RetT visitExpr(const Expr &) { llvm_unreachable("unhandled hir expression"); }

private:
  Derived &self(void) { return static_cast<Derived &>(*this); }
};

} // namespace funcy::hir