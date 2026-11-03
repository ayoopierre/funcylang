#include "funcy/hir/JsonParser.h"

#include <llvm/ADT/StringSwitch.h>
#include <llvm/Support/JSON.h>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "funcy/hir/AST.h"

using namespace llvm;

/*
  Parsing follows the fromJSON convention of llvm/Support/JSON.h. Every
  type has a fromJSON overload which reports failures to json::Path, and
  json::ObjectMapper calls these overloads for each field. Overloads have
  to live in funcy::hir so that ADL can find them from inside of LLVM
  templates. This does not work for builtin types, see parseChar.
*/
namespace funcy::hir {

using E = Ptr<Expr>;
using Es = std::vector<E>;
using Str = std::string;

bool fromJSON(const json::Value &v, E &out, json::Path p);

/* Used to give each element of Fs a field name of its own */
template <typename> using Field = StringLiteral;

/*
  Reads the given fields in order, and passes them on to constructor
  of T. Returns nullptr on failure, with error reported to the path.
*/
template <typename T, typename... Fs>
static Ptr<T> node(const json::Value &v, json::Path p, Field<Fs>... names) {
  json::ObjectMapper m(v, p);
  std::tuple<Fs...> fields;

  bool ok = m && std::apply([&](Fs &...f) { return (m.map(names, f) && ...); },
                            fields);
  if (!ok)
    return nullptr;

  return std::apply(
      [](Fs &...f) { return std::make_unique<T>(std::move(f)...); }, fields);
}

bool fromJSON(const json::Value &v, Usage &u, json::Path p) {
  std::optional<StringRef> str = v.getAsString();
  /* clang-format off */
  std::optional<Usage> usage = StringSwitch<std::optional<Usage>>(str.value_or(""))
      .Case("0", Usage::Unused)
      .Case("?", Usage::Maybe)
      .Case("1", Usage::Once)
      .Case("S", Usage::Strict)
      .Case("L", Usage::Lazy)
      .Default(std::nullopt);
  /* clang-format on */
  if (!usage) {
    p.report("expected usage specifier");
    return false;
  }

  u = *usage;
  return true;
}

bool fromJSON(const json::Value &v, Binding &b, json::Path p) {
  json::ObjectMapper m(v, p);
  return m && m.map("loc", b.loc) && m.map("usage", b.usage);
}

bool fromJSON(const json::Value &v, MatchExpr::Alt &a, json::Path p) {
  json::ObjectMapper m(v, p);
  return m && m.map("tag", a._tag) && m.map("binds", a._bindings) &&
         m.map("body", a._body);
}

static Ptr<CharExpr> parseChar(const json::Value &v, json::Path p) {
  json::ObjectMapper m(v, p);
  Str val;
  if (!m || !m.map("val", val))
    return nullptr;

  if (val.size() != 1) {
    p.field("val").report("expected a single character");
    return nullptr;
  }
  return std::make_unique<CharExpr>(val[0]);
}

bool fromJSON(const json::Value &v, E &out, json::Path p) {
  const json::Object *o = v.getAsObject();
  if (!o) {
    p.report("expected expression object");
    return false;
  }

  std::optional<StringRef> expr = o->getString("expr");
  if (!expr) {
    p.field("expr").report("expected expression kind");
    return false;
  }

  /* clang-format off */
  StringRef k = *expr;
  if      (k == "func")  out = node<FuncRefExpr, Str>(v, p, "name");
  else if (k == "caf")   out = node<CafRefExpr, Str>(v, p, "name");
  else if (k == "blt")   out = node<BltRefExpr, Str>(v, p, "name");
  else if (k == "loc")   out = node<LocRefExpr, LocId>(v, p, "loc");
  else if (k == "app")   out = node<AppExpr, E, Es>(v, p, "func", "args");
  else if (k == "let")   out = node<LetExpr, Binding, E, E>(v, p, "loc", "bind", "body");
  else if (k == "if")    out = node<IfExpr, E, E, E>(v, p, "cond", "then", "else");
  else if (k == "match") out = node<MatchExpr, E, std::vector<MatchExpr::Alt>>(v, p, "scrutinee", "alts");
  else if (k == "pack")  out = node<PackExpr, Str, std::uint64_t>(v, p, "tag", "arity");
  else if (k == "int")   out = node<IntExpr, int>(v, p, "val");
  else if (k == "char")  out = parseChar(v, p);
  else if (k == "true")  out = node<TrueExpr>(v, p);
  else if (k == "false") out = node<FalseExpr>(v, p);
  else if (k == "unit")  out = node<UnitExpr>(v, p);
  else if (k == "world") out = node<WorldExpr>(v, p);
  else if (k == "error") out = node<ErrorExpr>(v, p);
  else {
    p.field("expr").report("unrecognised expression kind");
    return false;
  }
  /* clang-format on */

  return out != nullptr;
}

bool fromJSON(const json::Value &v, Ptr<FuncDefExpr> &out, json::Path p) {
  out = node<FuncDefExpr, Str, std::vector<Binding>, E>(v, p, "name", "args",
                                                        "body");
  return out != nullptr;
}

bool fromJSON(const json::Value &v, Ptr<CafDefExpr> &out, json::Path p) {
  out = node<CafDefExpr, Str, E>(v, p, "name", "body");
  return out != nullptr;
}

bool fromJSON(const json::Value &v, Program &program, json::Path p) {
  json::ObjectMapper m(v, p);
  if (!m || !m.mapOptional("funcs", program.funcs) ||
      !m.mapOptional("cafs", program.cafs))
    return false;

  const json::Object *o = v.getAsObject();
  if (!o->get("funcs") && !o->get("cafs")) {
    p.report("program has to contain either funcs or cafs");
    return false;
  }

  for (const Ptr<FuncDefExpr> &func : program.funcs)
    program.funcByName[func->getName()] = func.get();
  for (const Ptr<CafDefExpr> &caf : program.cafs)
    program.cafByName[caf->getName()] = caf.get();

  return true;
}

Expected<Program> parseProgram2(StringRef json, StringRef fileName) {
  Expected<json::Value> parsed = json::parse(json);
  if (!parsed)
    return parsed.takeError();

  json::Path::Root root(fileName);
  Program program;
  if (!fromJSON(*parsed, program, root))
    return root.getError();

  return program;
}

} // namespace funcy::hir
