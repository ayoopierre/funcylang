#pragma once

#include <funcy/hir/AST.h>
#include <llvm/Support/ErrorHandling.h>

namespace funcy::hir {

/*
  Typical for RTTI-les codebase. This is a CRTP visitor.
  Essentially be providing self type as template argument
  we can provide functionality ro provide refrence to self
  in correct runtime type, with no RTTI mechanisms. Due to
  the fact that we provide no virtual functios, the dispatch
  depends on type of object being held.
*/
template <typename Derived, typename RetT = void> class ExprVisitor {
public:
  RetT visit(const Expr &e) {
    switch (e.getKind()) {

#define HIR_EXPR(K, C)                                                         \
  case Expr::Kind::K:                                                          \
    return self().visit_impl(static_cast<const C &>(e));
#include <funcy/hir/hirExprs.h>
    }

    llvm_unreachable("visit called on non expr node");
  }

/*
  Here we provide a default implementation which faults.
  If derived class does not implement a function - calling
  on derived type shall call base class. Here it will fallback
  to generic Expr visitor which ends up in `llvm_unreachable`.
*/
#define HIR_EXPR(K, C)                                                         \
  RetT visit_impl(const C &e) { return self().visitExpr(e); }
#include <funcy/hir/hirExprs.h>

  RetT visit_impl(const Expr &) { llvm_unreachable("unhandled hir expression"); }

private:
  Derived &self(void) { return static_cast<Derived &>(*this); }
};

} // namespace funcy::hir