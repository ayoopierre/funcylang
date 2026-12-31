#include "funcy/hir/JsonParser.h"

#include <llvm/ADT/StringSwitch.h>
#include <llvm/Support/Casting.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/MathExtras.h>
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
using Ty = Ptr<Type>;
using Tys = std::vector<Ty>;

bool fromJSON(const json::Value &v, E &out, json::Path p);
bool fromJSON(const json::Value &v, Ty &out, json::Path p);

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

/* Same as node, but first reads the "type" field every expression has */
template <typename T, typename... Fs>
static Ptr<T> exprNode(const json::Value &v, json::Path p, Field<Fs>... names) {
  return node<T, Ty, Fs...>(v, p, "type", names...);
}

static bool isScalar(const Type &t) {
  switch (t.getKind()) {
  case Type::Kind::I1:
  case Type::Kind::I8:
  case Type::Kind::I32:
  case Type::Kind::I64:
  case Type::Kind::F32:
  case Type::Kind::F64:
    return true;
  default:
    return false;
  }
}

/* Shapes are static, and elements are scalars */
static Ptr<Tensor> parseTensorType(const json::Value &v, json::Path p) {
  auto tensor =
      node<Tensor, std::vector<std::int64_t>, Ty>(v, p, "shape", "datatype");
  if (!tensor)
    return nullptr;

  for (std::size_t i = 0; i < tensor->getShape().size(); ++i)
    if (tensor->getShape()[i] < 0) {
      p.field("shape").index(i).report("expected a non-negative dimension");
      return nullptr;
    }
  if (!isScalar(tensor->getFieldType())) {
    p.field("datatype").report("expected a scalar element type");
    return nullptr;
  }
  return tensor;
}

bool fromJSON(const json::Value &v, Ty &out, json::Path p) {
  const json::Object *o = v.getAsObject();
  if (!o) {
    p.report("expected type object");
    return false;
  }

  std::optional<StringRef> name = o->getString("name");
  if (!name) {
    p.field("name").report("expected type name");
    return false;
  }

  /* clang-format off */
  StringRef n = *name;
  if      (n == "any")      out = node<AnyType>(v, p);
  else if (n == "unit")     out = node<UnitType>(v, p);
  else if (n == "world")    out = node<WorldType>(v, p);
  else if (n == "pack")     out = node<PackType>(v, p);
  else if (n == "i1")       out = node<I1Type>(v, p);
  else if (n == "i8")       out = node<I8Type>(v, p);
  else if (n == "i32")      out = node<I32Type>(v, p);
  else if (n == "i64")      out = node<I64Type>(v, p);
  else if (n == "f32")      out = node<F32Type>(v, p);
  else if (n == "f64")      out = node<F64Type>(v, p);
  else if (n == "function") out = node<FuncType, Tys, Ty>(v, p, "args", "ret");
  else if (n == "tensor")   out = parseTensorType(v, p);
  else {
    p.field("name").report("unrecognised type name");
    return false;
  }
  /* clang-format on */

  return out != nullptr;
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
  return m && m.map("loc", b.loc) && m.map("usage", b.usage) &&
         m.map("type", b.type);
}

bool fromJSON(const json::Value &v, MatchExpr::Alt &a, json::Path p) {
  json::ObjectMapper m(v, p);
  return m && m.map("tag", a._tag) && m.map("binds", a._bindings) &&
         m.map("body", a._body);
}

bool fromJSON(const json::Value &v, SrcLoc &s, json::Path p) {
  json::ObjectMapper m(v, p);
  return m && m.map("path", s.path) && m.map("line", s.line) &&
         m.map("col", s.col);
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

/* One integer element of a tensor literal, checked against its type */
static bool parseIntElement(const json::Value &v, Type::Kind kind,
                            std::int64_t &out, json::Path p) {
  if (kind == Type::Kind::I1) {
    std::optional<bool> val = v.getAsBoolean();
    if (!val)
      p.report("expected true or false");
    out = val.value_or(false);
    return val.has_value();
  }

  std::optional<std::int64_t> val = v.getAsInteger();
  if (!val) {
    p.report("expected an integer");
    return false;
  }
  /* i8 is a character code, the other types are signed */
  if ((kind == Type::Kind::I8 && !isUInt<8>(*val)) ||
      (kind == Type::Kind::I32 && !isInt<32>(*val))) {
    p.report("value does not fit the element type");
    return false;
  }
  out = *val;
  return true;
}

static Ptr<TensorExpr> parseTensor(const json::Value &v, json::Path p) {
  json::ObjectMapper m(v, p);
  Ty type;
  if (!m || !m.map("type", type))
    return nullptr;

  const auto *tensor = dyn_cast<Tensor>(type.get());
  if (!tensor) {
    p.field("type").report("expected a tensor type");
    return nullptr;
  }

  const json::Array *elements = v.getAsObject()->getArray("vals");
  if (!elements) {
    p.field("vals").report("expected an array of values");
    return nullptr;
  }

  std::uint64_t count = 1;
  for (std::int64_t dim : tensor->getShape())
    count *= dim;
  if (elements->size() != count) {
    p.field("vals").report("number of values does not match the shape");
    return nullptr;
  }

  const Type::Kind kind = tensor->getFieldType().getKind();
  json::Path vals = p.field("vals");

  if (kind == Type::Kind::F32 || kind == Type::Kind::F64) {
    TensorExpr::Floats floats(count);
    for (std::size_t i = 0; i < count; ++i)
      if (!json::fromJSON((*elements)[i], floats[i], vals.index(i)))
        return nullptr;
    return std::make_unique<TensorExpr>(std::move(type), std::move(floats));
  }

  TensorExpr::Ints ints(count);
  for (std::size_t i = 0; i < count; ++i)
    if (!parseIntElement((*elements)[i], kind, ints[i], vals.index(i)))
      return nullptr;
  return std::make_unique<TensorExpr>(std::move(type), std::move(ints));
}

/* Error takes the type of its context, unless the frontend gives one */
static Ptr<ErrorExpr> parseError(const json::Value &v, json::Path p) {
  json::ObjectMapper m(v, p);
  Ty type;
  if (!m || !m.mapOptional("type", type))
    return nullptr;

  if (!type)
    type = std::make_unique<AnyType>();
  return std::make_unique<ErrorExpr>(std::move(type));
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
  if      (k == "func")  out = exprNode<FuncRefExpr, Str>(v, p, "name");
  else if (k == "caf")   out = exprNode<CafRefExpr, Str>(v, p, "name");
  else if (k == "blt")   out = exprNode<BltRefExpr, Str>(v, p, "name");
  else if (k == "loc")   out = exprNode<LocRefExpr, LocId>(v, p, "loc");
  else if (k == "app")   out = exprNode<AppExpr, E, Es>(v, p, "func", "args");
  else if (k == "let")   out = exprNode<LetExpr, Binding, E, E>(v, p, "loc", "bind", "body");
  else if (k == "if")    out = exprNode<IfExpr, E, E, E>(v, p, "cond", "then", "else");
  else if (k == "match") out = exprNode<MatchExpr, E, std::vector<MatchExpr::Alt>>(v, p, "scrutinee", "alts");
  else if (k == "pack")  out = exprNode<PackExpr, std::uint64_t, std::uint64_t>(v, p, "tag", "arity");
  else if (k == "i32")   out = node<I32Expr, int>(v, p, "val");
  else if (k == "i64")   out = node<I64Expr, std::int64_t>(v, p, "val");
  else if (k == "f32")   out = node<F32Expr, double>(v, p, "val");
  else if (k == "f64")   out = node<F64Expr, double>(v, p, "val");
  else if (k == "char")  out = parseChar(v, p);
  else if (k == "tensor") out = parseTensor(v, p);
  else if (k == "true")  out = node<TrueExpr>(v, p);
  else if (k == "false") out = node<FalseExpr>(v, p);
  else if (k == "unit")  out = node<UnitExpr>(v, p);
  else if (k == "world") out = node<WorldExpr>(v, p);
  else if (k == "error") out = parseError(v, p);
  else {
    p.field("expr").report("unrecognised expression kind");
    return false;
  }
  /* clang-format on */

  if (!out)
    return false;

  /* Any expression may carry its source location */
  SrcLoc src;
  if (!json::ObjectMapper(v, p).mapOptional("src", src))
    return false;
  out->setSrcLoc(std::move(src));
  return true;
}

bool fromJSON(const json::Value &v, Ptr<FuncDef> &out, json::Path p) {
  out = node<FuncDef, Str, std::vector<Binding>, Ty, E>(v, p, "name", "args",
                                                        "ret", "body");
  return out != nullptr;
}

bool fromJSON(const json::Value &v, Ptr<CafDef> &out, json::Path p) {
  out = node<CafDef, Str, Ty, E>(v, p, "name", "type", "body");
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

  for (const Ptr<FuncDef> &func : program.funcs)
    program.funcByName[func->getName()] = func.get();
  for (const Ptr<CafDef> &caf : program.cafs)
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
