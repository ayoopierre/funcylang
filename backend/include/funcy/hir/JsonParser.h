#pragma once

#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/JSON.h>

#include "funcy/hir/AST.h"
#include "funcy/hir/Program.h"

namespace funcy::hir {

llvm::Expected<Program> parseProgram(llvm::StringRef json,
                                     llvm::StringRef fileName);

bool fromJSON(const llvm::json::Value &v, Usage &u, llvm::json::Path p);
bool fromJSON(const llvm::json::Value &v, Binding &u, llvm::json::Path p);

/*
    Used template specialization such that dispatch to parser
    routine is convinient and is compiled to direct fn call.
*/
template <typename T> struct JsonParseRule {};

template <> struct JsonParseRule<FuncDefExpr> {
  static llvm::Expected<FuncDefExprPtr> parse(const llvm::json::Object &o,
                                              llvm::json::Path p) {
    auto name = o.getString("name");
    if (!name) {
      p.report("No function name");
      return llvm::createStringError(
          "Function definition shall provide function name");
    }

    const llvm::json::Array *argsArray = o.getArray("args");
    if (!argsArray) {
      p.report("Function definition has no args");
      return llvm::createStringError("Function definition should provide args");
    }

    const llvm::json::Object *jsonBody = o.getObject("body");
    if (!jsonBody) {
      p.report("No function body");
      return llvm::createStringError("Function definition should provide body");
    }

    std::vector<Binding> args;
    ExprPtr body;

    return std::make_unique<FuncDefExpr>(name->str(), std::move(args),
                                         std::move(body));
  }
};

template <> struct JsonParseRule<CafDefExpr> {
  static llvm::Expected<CafDefExpr> parse(const llvm::json::Value &v,
                                          llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<FuncRefExpr> {
  static llvm::Expected<FuncRefExpr> parse(const llvm::json::Value &v,
                                           llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<CafRefExpr> {
  static llvm::Expected<CafRefExpr> parse(const llvm::json::Value &v,
                                          llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<BltRefExpr> {
  static llvm::Expected<BltRefExpr> parse(const llvm::json::Value &v,
                                          llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<LocRefExpr> {
  static llvm::Expected<LocRefExpr> parse(const llvm::json::Value &v,
                                          llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<AppExpr> {
  static llvm::Expected<AppExpr> parse(const llvm::json::Value &v,
                                       llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<LetExpr> {
  static llvm::Expected<LetExpr> parse(const llvm::json::Value &v,
                                       llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<IfExpr> {
  static llvm::Expected<IfExpr> parse(const llvm::json::Value &v,
                                      llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<MatchExpr> {
  static llvm::Expected<MatchExpr> parse(const llvm::json::Value &v,
                                         llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<PackExpr> {
  static llvm::Expected<PackExpr> parse(const llvm::json::Value &v,
                                        llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<IntExpr> {
  static llvm::Expected<IntExpr> parse(const llvm::json::Value &v,
                                       llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<CharExpr> {
  static llvm::Expected<CharExpr> parse(const llvm::json::Value &v,
                                        llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<TrueExpr> {
  static llvm::Expected<TrueExpr> parse(const llvm::json::Value &v,
                                        llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<FalseExpr> {
  static llvm::Expected<FalseExpr> parse(const llvm::json::Value &v,
                                         llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<WorldExpr> {
  static llvm::Expected<WorldExpr> parse(const llvm::json::Value &v,
                                         llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

template <> struct JsonParseRule<ErrorExpr> {
  static llvm::Expected<ErrorExpr> parse(const llvm::json::Value &v,
                                         llvm::json::Path p) {
    (void)v;
    (void)p;
    return llvm::createStringError("Faield");
  }
};

/* Generic parser rule type */
template <> struct JsonParseRule<void> {
  /* Generic parser callable */
  using GenericParseCallable = std::function<llvm::Expected<ExprPtr>(
      const llvm::json::Object &, llvm::json::Path)>;
  using IteratorType =
      std::unordered_map<std::string, GenericParseCallable>::const_iterator;

  /* Dispatch map */
  static const std::unordered_map<std::string, GenericParseCallable>
      dispatchMap;

  static llvm::Expected<ExprPtr> parse(const llvm::json::Object &o,
                                       llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr) {
      p.report("Expression should have expr specifier");
      return llvm::createStringError("Expression with no expr specifier");
    }

    IteratorType it = dispatchMap.find(expr->str());

    if ((dispatchMap.end()) == it) {
      p.report("Unrecognised expr type");
      return llvm::createStringError("Unrecognised expression type");
    }

    GenericParseCallable callable = it->second;
    return callable(o, p);
  }
};

/* clang-format off */
inline const std::unordered_map<
    std::string,
    JsonParseRule<void>::GenericParseCallable
>JsonParseRule<void>::dispatchMap = 
{
{
        "func", 
        [](const llvm::json::Object &o, llvm::json::Path p) 
       {
           auto funcDefPtr = JsonParseRule<FuncDefExpr>::parse(o, p);
           Expr *exprRawPtr = funcDefPtr->release();
           return std::unique_ptr<Expr>(exprRawPtr);
        }
    },
};
/* clang-format on */
} // namespace funcy::hir