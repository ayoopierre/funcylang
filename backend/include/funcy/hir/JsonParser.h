#pragma once

#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/JSON.h>

#include "funcy/hir/AST.h"
#include "funcy/hir/Program.h"

/*
    TODO:
    1. Make sure that the errors are propagated properly
    2. Make sure that erronous JSON path is registered properly
    3. Compress parsing. We share some validation code between cbs.
*/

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

/*
    Generic Expr parser, disptach table at the bottom. The
    idea is we enter Expr represented as a JSON object, and
    check for expression type in runtime via "expr" field. We
    have simple wrapper that will dispatch to the template specialized
    version and return generic Expr.
*/
template <> struct JsonParseRule<void> {
  using GenericParseCallable = std::function<llvm::Expected<Ptr<Expr>>(
      const llvm::json::Object &, llvm::json::Path)>;

  using IteratorType =
      std::unordered_map<std::string, GenericParseCallable>::const_iterator;

  /* Dispatch map */
  static const std::unordered_map<std::string, GenericParseCallable>
      dispatchMap;

  static llvm::Expected<Ptr<Expr>> parse(const llvm::json::Object &o,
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

    return (it->second)(o, p);
  }
};
/*
  TODO: According to hir spec function definition and CAF
  definition is not actually a expression. Should probably
  change this.
*/
template <> struct JsonParseRule<FuncDefExpr> {
  static llvm::Expected<Ptr<FuncDefExpr>> parse(const llvm::json::Object &o,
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

    /* Parse arg list */
    std::vector<Binding> args;
    for (const auto &arg : *argsArray) {
      const llvm::json::Object *argObject = arg.getAsObject();
      (void)argObject;
      /* TODO: How exactly to we provide argument binding in hir  */
    }

    /* Parse body */
    auto body = JsonParseRule<void>::parse(*jsonBody, p);
    if (!body) {
      return body.takeError();
    }

    /* clang-format off */
    return std::make_unique<FuncDefExpr>(
        name->str(), 
        std::move(args),
        std::move(*body)
    );
    /* clang-format on */
  }
};

template <> struct JsonParseRule<CafDefExpr> {
  static llvm::Expected<Ptr<CafDefExpr>> parse(const llvm::json::Object &o,
                                               llvm::json::Path p) {
    auto name = o.getString("name");
    if (!name) {
      p.report("CAF expression should have name");
      return llvm::createStringError("CAF expression should have name");
    }

    const llvm::json::Object *jsonBody = o.getObject("body");
    if (!jsonBody) {
      p.report("CAF expression should have a body");
      return llvm::createStringError("CAF expression should have body");
    }

    auto body = JsonParseRule<void>::parse(*jsonBody, p);
    return std::make_unique<CafDefExpr>(name->str(), std::move(*body));
  }
};

template <> struct JsonParseRule<FuncRefExpr> {
  static llvm::Expected<Ptr<FuncRefExpr>> parse(const llvm::json::Object &o,
                                                llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr) {
      return llvm::createStringError(
          "Function refrence expression should have expr");
    }

    if (expr != "func") {
      return llvm::createStringError("Not a function refrence");
    }

    auto name = o.getString("name");
    if (!name) {
      return llvm::createStringError("Function refrence should name refrence");
    }

    return std::make_unique<FuncRefExpr>(name->str());
  }
};

template <> struct JsonParseRule<CafRefExpr> {
  static llvm::Expected<Ptr<CafRefExpr>> parse(const llvm::json::Object &o,
                                               llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr) {
      return llvm::createStringError(
          "Caf refrence expression should have expr");
    }

    if (expr != "caf") {
      return llvm::createStringError("Not a CAF refrence");
    }

    auto name = o.getString("name");
    if (!name) {
      return llvm::createStringError("CAF refrence should name refrence");
    }

    return std::make_unique<CafRefExpr>(name->str());
  }
};

template <> struct JsonParseRule<BltRefExpr> {
  static llvm::Expected<Ptr<BltRefExpr>> parse(const llvm::json::Object &o,
                                               llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr) {
      return llvm::createStringError(
          "Caf refrence expression should have expr");
    }

    if (expr != "caf") {
      return llvm::createStringError("Not a CAF refrence");
    }

    auto name = o.getString("name");
    if (!name) {
      return llvm::createStringError("CAF refrence should name refrence");
    }

    return std::make_unique<BltRefExpr>(name->str());
  }
};

template <> struct JsonParseRule<LocRefExpr> {
  static llvm::Expected<Ptr<LocRefExpr>> parse(const llvm::json::Object &o,
                                               llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr) {
      return llvm::createStringError(
          "Loc refrence expression should have expr");
    }

    if (expr != "loc") {
      return llvm::createStringError("Not a loc refrence");
    }

    auto loc = o.getInteger("loc");
    if (!loc) {
      return llvm::createStringError("Loc refrence should name refrence");
    }

    return std::make_unique<LocRefExpr>(loc.value());
  }
};

template <> struct JsonParseRule<AppExpr> {
  static llvm::Expected<Ptr<AppExpr>> parse(const llvm::json::Object &o,
                                            llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr)
      return llvm::createStringError(
          "App refrence expression should have expr");

    if (expr != "app")
      return llvm::createStringError("Not a app refrence");

    const llvm::json::Object *func = o.getObject("func");
    if (!func)
      return llvm::createStringError(
          "Application expression should have func field");

    auto funcExpr = JsonParseRule<void>::parse(*func, p.field("func"));
    if (!funcExpr)
      return llvm::createStringError("Failed to parse func in app expr");

    const llvm::json::Array *argsJson = o.getArray("args");
    std::vector<Ptr<Expr>> args;
    for (const auto &arg : *argsJson) {
      auto argExpr =
          JsonParseRule<void>::parse(*arg.getAsObject(), p.field("args[]"));

      if (!argExpr)
        return llvm::createStringError("Failed to parse arg in app expr");

      args.emplace_back(argExpr->release());
    }

    return std::make_unique<AppExpr>(std::unique_ptr<Expr>(funcExpr->release()),
                                     std::move(args));
  }
};

template <> struct JsonParseRule<LetExpr> {
  static llvm::Expected<Ptr<LetExpr>> parse(const llvm::json::Object &o,
                                            llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr || expr != "let")
      return llvm::createStringError("Not let expr where let expected");

    /* Parse loc */
    const llvm::json::Object *locJson = o.getObject("loc");
    if (!locJson)
      return llvm::createStringError("Let expr with no loc");
    auto loc = JsonParseRule<LocRefExpr>::parse(*locJson, p.field("loc"));
    if (!loc)
      return llvm::createStringError("Failed to parse loc");

    /* Parse bind */
    const llvm::json::Object *bindJson = o.getObject("bind");
    if (!bindJson)
      return llvm::createStringError("Let expr with no bind");
    auto bind = JsonParseRule<void>::parse(*bindJson, p.field("bind"));
    if (!bind)
      return llvm::createStringError("Failed to parse bind");

    /* Parse body */
    const llvm::json::Object *bodyJson = o.getObject("body");
    if (!bodyJson)
      return llvm::createStringError("Let expr with no body");
    auto body = JsonParseRule<void>::parse(*bodyJson, p.field("bind"));
    if (!bind)
      return llvm::createStringError("Failed to parse body");

    return std::make_unique<LetExpr>(
        std::unique_ptr<LocRefExpr>(loc->release()),
        std::unique_ptr<Expr>(bind->release()),
        std::unique_ptr<Expr>(body->release()));
  }
};

template <> struct JsonParseRule<IfExpr> {
  static llvm::Expected<Ptr<IfExpr>> parse(const llvm::json::Object &o,
                                           llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr || expr != "if")
      return llvm::createStringError("No if expr where if expeceted");

    /* Parse cond */
    const llvm::json::Object *condJson = o.getObject("cond");
    if (!condJson)
      return llvm::createStringError("If expr with no cond");
    auto cond = JsonParseRule<void>::parse(*condJson, p.field("cond"));
    if (!cond)
      return llvm::createStringError("Failed to parse cond");

    /* Parse then */
    const llvm::json::Object *thenJson = o.getObject("then");
    if (!thenJson)
      return llvm::createStringError("If expr with no then");
    auto then = JsonParseRule<void>::parse(*thenJson, p.field("then"));
    if (!then)
      return llvm::createStringError("Failed to parse then");

    /* Parse else */
    const llvm::json::Object *elseJson = o.getObject("else");
    if (!elseJson)
      return llvm::createStringError("If expr with no else");
    auto _else = JsonParseRule<void>::parse(*elseJson, p.field("else"));
    if (!_else)
      return llvm::createStringError("Failed to parse else");

    return std::make_unique<IfExpr>(std::unique_ptr<Expr>(cond->release()),
                                    std::unique_ptr<Expr>(then->release()),
                                    std::unique_ptr<Expr>(_else->release()));
  }
};

template <> struct JsonParseRule<MatchExpr> {
  static llvm::Expected<Ptr<MatchExpr>> parse(const llvm::json::Object &o,
                                              llvm::json::Path p) {
    auto expr = o.getString("expr");
    if (!expr || expr != "match")
      return llvm::createStringError("No match expr where match expeceted");

    const llvm::json::Object *scrutineeJson = o.getObject("scrutinee");
    if (scrutineeJson)
      return llvm::createStringError("Match expr with no scrutinee");
    auto scrutinee =
        JsonParseRule<void>::parse(*scrutineeJson, p.field("then"));
    if (!scrutinee)
      return llvm::createStringError("Failed to parse then");

    std::vector<MatchExpr::Alt> alts;
    const llvm::json::Array *altsJson = o.getArray("alts");
    if (!altsJson)
      return llvm::createStringError("No alternatives in match expr");
    for (const auto &alt : *altsJson) {
      const llvm::json::Object *altJson = alt.getAsObject();

      /* Parse tag */
      auto tag = altJson->getString("tag");
      if (!tag)
        return llvm::createStringError("Alt expression in match with no tag");

      /* Parse binds*/
      /* Parse body */
    }

    return llvm::createStringError("Parsing not finished");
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

/* clang-format off */
template <typename T>
std::function<
  llvm::Expected<Ptr<Expr>>(
    const llvm::json::Object &,
    llvm::json::Path
  )
> makeGenericCallable(void) {
  return [](const llvm::json::Object &o, llvm::json::Path p) -> llvm::Expected<Ptr<Expr>> {
    llvm::Expected<Ptr<T>> expectExpr = JsonParseRule<T>::parse(o, p);
    if(!expectExpr) return expectExpr.takeError();
    /* Transfer ownership into Expr typed pointer */
    return std::unique_ptr<Expr>(expectExpr->release());
  };
}

inline const std::unordered_map<
    std::string,
    JsonParseRule<void>::GenericParseCallable
>JsonParseRule<void>::dispatchMap = {
    {"func", makeGenericCallable<FuncDefExpr>()},
    {"caf", makeGenericCallable<CafDefExpr>()}
};
/* clang-format on */
} // namespace funcy::hir