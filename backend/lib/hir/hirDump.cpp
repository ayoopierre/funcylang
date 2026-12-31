#include <llvm/Support/Casting.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/raw_ostream.h>

#include <funcy/hir/AST.h>
#include <funcy/hir/ExprVisitor.h>
#include <funcy/hir/Program.h>
#include <funcy/hir/hirDump.h>

namespace funcy::hir {

/*
  Dumps the program back into (roughly) the JSON format it was loaded from.
  Types are dumped by name only.
*/
class HirDumper : public ExprVisitor<HirDumper, void> {
public:
  HirDumper() : J(llvm::outs(), /*IndentSize=*/2) {}

  void run(const Program &program) {
    J.object([&] {
      J.attributeArray("funcs", [&] {
        for (const auto &func : program.funcs)
          J.object([&] {
            J.attribute("name", func->getName());
            J.attributeArray("args", [&] {
              for (const auto &arg : func->getArgs())
                binding(arg);
            });
            J.attribute("ret", func->getRetType().getName());
            sub("body", *func->getBody());
          });
      });
      J.attributeArray("cafs", [&] {
        for (const auto &caf : program.cafs)
          J.object([&] {
            J.attribute("name", caf->getName());
            J.attribute("type", caf->getType().getName());
            sub("body", *caf->getBody());
          });
      });
    });
    llvm::outs() << '\n';
  }

/* Declare here only */
#define HIR_EXPR(K, C) void visit_impl(const C &e);
#include <funcy/hir/hirExprs.h>

private:
  /* Writes an expression object: common "expr" and "type", then `fields` */
  template <typename F>
  void expr(const Expr &e, llvm::StringRef kind, F &&fields) {
    J.object([&] {
      J.attribute("expr", kind);
      J.attribute("type", e.getType().getName());
      if (const SrcLoc &src = e.getSrcLoc(); !src.path.empty())
        J.attributeObject("src", [&] {
          J.attribute("path", src.path);
          J.attribute("line", src.line);
          J.attribute("col", src.col);
        });
      fields();
    });
  }

  void expr(const Expr &e, llvm::StringRef kind) {
    expr(e, kind, [] {});
  }

  /* Writes `"key": <expr>` */
  void sub(llvm::StringRef key, const Expr &e) {
    J.attributeBegin(key);
    visit(e);
    J.attributeEnd();
  }

  void binding(const Binding &b) {
    J.object([&] {
      J.attribute("loc", b.loc);
      J.attribute("usage", usageName(b.usage));
      J.attribute("type", b.type->getName());
    });
  }

  static llvm::StringRef usageName(Usage u) {
    switch (u) {
    case Usage::Unused:
      return "0";
    case Usage::Maybe:
      return "?";
    case Usage::Once:
      return "1";
    case Usage::Strict:
      return "S";
    case Usage::Lazy:
      return "L";
    }
    return "<invalid>";
  }

  llvm::json::OStream J;
};

void HirDumper::visit_impl(const FuncRefExpr &e) {
  expr(e, "func", [&] { J.attribute("name", e.getFuncName()); });
}

void HirDumper::visit_impl(const CafRefExpr &e) {
  expr(e, "caf", [&] { J.attribute("name", e.getCafName()); });
}

void HirDumper::visit_impl(const BltRefExpr &e) {
  expr(e, "blt", [&] { J.attribute("name", e.getBltName()); });
}

void HirDumper::visit_impl(const LocRefExpr &e) {
  expr(e, "loc", [&] { J.attribute("loc", e.getLocId()); });
}

void HirDumper::visit_impl(const AppExpr &e) {
  expr(e, "app", [&] {
    sub("func", *e.getFunc());
    J.attributeArray("args", [&] {
      for (const auto &arg : e.getArgs())
        visit(*arg);
    });
  });
}

void HirDumper::visit_impl(const LetExpr &e) {
  expr(e, "let", [&] {
    J.attributeBegin("loc");
    binding(e.getBinding());
    J.attributeEnd();
    sub("bind", *e.getBindExpr());
    sub("body", *e.getBody());
  });
}

void HirDumper::visit_impl(const IfExpr &e) {
  expr(e, "if", [&] {
    sub("cond", *e.getCond());
    sub("then", *e.getThen());
    sub("else", *e.getElse());
  });
}

void HirDumper::visit_impl(const MatchExpr &e) {
  expr(e, "match", [&] {
    sub("scrutinee", *e.getScrutinee());
    J.attributeArray("alts", [&] {
      for (const auto &alt : e.getAlts())
        J.object([&] {
          J.attribute("tag", alt._tag);
          J.attributeArray("binds", [&] {
            for (const auto &b : alt._bindings)
              binding(b);
          });
          sub("body", *alt._body);
        });
    });
  });
}

void HirDumper::visit_impl(const PackExpr &e) {
  expr(e, "pack", [&] {
    J.attribute("tag", e.getTag());
    J.attribute("arity", e.getArity());
  });
}

void HirDumper::visit_impl(const I32Expr &e) {
  expr(e, "i32", [&] { J.attribute("val", e.getVal()); });
}

void HirDumper::visit_impl(const I64Expr &e) {
  expr(e, "i64", [&] { J.attribute("val", e.getVal()); });
}

void HirDumper::visit_impl(const F32Expr &e) {
  expr(e, "f32", [&] { J.attribute("val", e.getVal()); });
}

void HirDumper::visit_impl(const F64Expr &e) {
  expr(e, "f64", [&] { J.attribute("val", e.getVal()); });
}

void HirDumper::visit_impl(const CharExpr &e) {
  expr(e, "char", [&] { J.attribute("val", std::string(1, e.getVal())); });
}

void HirDumper::visit_impl(const TensorExpr &e) {
  const bool isBool = llvm::isa<I1Type>(e.getTensorType().getFieldType());
  expr(e, "tensor", [&] {
    J.attributeArray("vals", [&] {
      if (const auto *floats = std::get_if<TensorExpr::Floats>(&e.getVals()))
        for (double val : *floats)
          J.value(val);
      else
        for (std::int64_t val : std::get<TensorExpr::Ints>(e.getVals()))
          isBool ? J.value(val != 0) : J.value(val);
    });
  });
}

void HirDumper::visit_impl(const TrueExpr &e) { expr(e, "true"); }
void HirDumper::visit_impl(const FalseExpr &e) { expr(e, "false"); }
void HirDumper::visit_impl(const UnitExpr &e) { expr(e, "unit"); }
void HirDumper::visit_impl(const WorldExpr &e) { expr(e, "world"); }
void HirDumper::visit_impl(const ErrorExpr &e) { expr(e, "error"); }

void dumpHirProgram(const Program &program) { HirDumper().run(program); }

} // namespace funcy::hir
