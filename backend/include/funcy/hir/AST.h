#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <funcy/hir/hirTypes.h>
#include <funcy/utils.hpp>

namespace funcy::hir {

using LocId = std::uint64_t;

enum class Usage : std::uint8_t { Unused, Maybe, Once, Strict, Lazy };

struct Binding {
  LocId loc;
  Usage usage;
  Ptr<Type> type;
};

/* Position in the funcylang source. Path is empty when it is not known */
struct SrcLoc {
  std::string path;
  unsigned line = 0;
  unsigned col = 0;
};

class Expr {
public:
  // clang-format off
  enum class Kind {
    Func, Caf, Blt, Loc, App, Let, If,
    Match, Pack, I32, I64, F32, F64, Char,
    Tensor, True, False, Unit, World, Error
  };
  // clang-format on

  inline Kind getKind() const { return kind; }
  /* Type of the value this expression evaluates to */
  inline const Type &getType() const { return *type; }
  inline const SrcLoc &getSrcLoc() const { return srcLoc; }
  inline void setSrcLoc(SrcLoc loc) { srcLoc = std::move(loc); }

  virtual ~Expr() = default;

protected:
  Expr(Kind kind, Ptr<Type> type) : kind(kind), type(std::move(type)) {}

private:
  Kind kind;
  Ptr<Type> type;
  SrcLoc srcLoc;
};

class FuncRefExpr : public Expr {
public:
  FuncRefExpr(Ptr<Type> type, std::string funcName)
      : Expr(Kind::Func, std::move(type)), _funcName(std::move(funcName)) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Func;
  }

  inline const std::string &getFuncName(void) const { return _funcName; }

private:
  std::string _funcName;
};

class CafRefExpr : public Expr {
public:
  CafRefExpr(Ptr<Type> type, std::string cafName)
      : Expr(Kind::Caf, std::move(type)), _cafName(std::move(cafName)) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Caf;
  }

  inline const std::string &getCafName(void) const { return _cafName; }

private:
  std::string _cafName;
};

class BltRefExpr : public Expr {
public:
  BltRefExpr(Ptr<Type> type, std::string bltName)
      : Expr(Kind::Blt, std::move(type)), _bltName(std::move(bltName)) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Blt;
  }

  inline const std::string &getBltName(void) const { return _bltName; }

private:
  std::string _bltName;
};

class LocRefExpr : public Expr {
public:
  LocRefExpr(Ptr<Type> type, LocId loc)
      : Expr(Kind::Loc, std::move(type)), _loc(loc) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Loc;
  }

  inline const LocId &getLocId(void) const { return _loc; }

private:
  LocId _loc;
};

class AppExpr : public Expr {
public:
  AppExpr(Ptr<Type> type, Ptr<Expr> &&func, std::vector<Ptr<Expr>> &&args)
      : Expr(Kind::App, std::move(type)), _func(std::move(func)),
        _args(std::move(args)) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::App;
  }

  inline const Ptr<Expr> &getFunc(void) const { return _func; }
  inline const std::vector<Ptr<Expr>> &getArgs(void) const { return _args; }

private:
  Ptr<Expr> _func;
  std::vector<Ptr<Expr>> _args;
};

/*
  Lowkey a syntax sugar for "materialization" of a result.
  Practically in dataflow sense this should be optimized away,
  during compilation we should remove this
*/
class LetExpr : public Expr {
public:
  LetExpr(Ptr<Type> type, Binding loc, Ptr<Expr> &&bind, Ptr<Expr> &&body)
      : Expr(Kind::Let, std::move(type)), _loc(std::move(loc)),
        _bind(std::move(bind)), _body(std::move(body)) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Let;
  }

  inline const Binding &getBinding(void) const { return _loc; }
  inline const Ptr<Expr> &getBindExpr(void) const { return _bind; }
  inline const Ptr<Expr> &getBody(void) const { return _body; }

private:
  Binding _loc;
  Ptr<Expr> _bind;
  Ptr<Expr> _body;
};

class IfExpr : public Expr {
public:
  IfExpr(Ptr<Type> type, Ptr<Expr> cond, Ptr<Expr> then, Ptr<Expr> _else)
      : Expr(Kind::If, std::move(type)), _cond(std::move(cond)),
        _then(std::move(then)), _else(std::move(_else)) {}

  inline static bool classof(const Expr *e) { return e->getKind() == Kind::If; }

  inline const Ptr<Expr> &getCond(void) const { return _cond; }
  inline const Ptr<Expr> &getThen(void) const { return _then; }
  inline const Ptr<Expr> &getElse(void) const { return _else; }

private:
  Ptr<Expr> _cond;
  Ptr<Expr> _then;
  Ptr<Expr> _else;
};

class MatchExpr : public Expr {
public:
  struct Alt {
    std::uint64_t _tag;
    std::vector<Binding> _bindings;
    Ptr<Expr> _body;
  };

  MatchExpr(Ptr<Type> type, Ptr<Expr> scrutinee, std::vector<Alt> alts)
      : Expr(Kind::Match, std::move(type)), _scrutinee(std::move(scrutinee)),
        _alts(std::move(alts)) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Match;
  }

  inline const Ptr<Expr> &getScrutinee(void) const { return _scrutinee; }
  inline const std::vector<Alt> &getAlts(void) const { return _alts; }

private:
  /*
  Type checker shall enforce that this expression will return pack
  expression. Maybe good idea for expression class for this?
   */
  Ptr<Expr> _scrutinee;
  std::vector<Alt> _alts;
};

class PackExpr : public Expr {
public:
  PackExpr(Ptr<Type> type, std::uint64_t tag, std::uint64_t arity)
      : Expr(Kind::Pack, std::move(type)), _tag(tag), _arity(arity) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Pack;
  }

  inline std::uint64_t getTag(void) const { return _tag; }
  inline std::uint64_t getArity(void) const { return _arity; }

private:
  std::uint64_t _tag;
  std::uint64_t _arity;
};

template <Expr::Kind K, typename TypeT, typename ValT>
class NumberExpr : public Expr {
public:
  NumberExpr(ValT val) : Expr(K, std::make_unique<TypeT>()), _val(val) {}

  inline static bool classof(const Expr *e) { return e->getKind() == K; }

  inline ValT getVal(void) const { return _val; }

private:
  ValT _val;
};

using I32Expr = NumberExpr<Expr::Kind::I32, I32Type, int>;
using I64Expr = NumberExpr<Expr::Kind::I64, I64Type, std::int64_t>;
/* Both hold a double (JSON number), f32 is rounded when it is lowered */
using F32Expr = NumberExpr<Expr::Kind::F32, F32Type, double>;
using F64Expr = NumberExpr<Expr::Kind::F64, F64Type, double>;

class CharExpr : public Expr {
public:
  CharExpr(char val)
      : Expr(Kind::Char, std::make_unique<I8Type>()), _val(val) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Char;
  }

  inline const char &getVal(void) const { return _val; }

private:
  char _val;
};

/*
  Tensor literal. Holds one value per element in row-major order: integers
  for i1 (0 or 1), i8, i32 and i64, doubles for f32 and f64. Both kinds are
  kept apart, because a double cannot represent every i64.
*/
class TensorExpr : public Expr {
public:
  using Ints = std::vector<std::int64_t>;
  using Floats = std::vector<double>;
  using Vals = std::variant<Ints, Floats>;

  TensorExpr(Ptr<Type> type, Vals vals)
      : Expr(Kind::Tensor, std::move(type)), _vals(std::move(vals)) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Tensor;
  }

  inline const Tensor &getTensorType(void) const {
    return static_cast<const Tensor &>(getType());
  }
  inline const Vals &getVals(void) const { return _vals; }

private:
  Vals _vals;
};

class TrueExpr : public Expr {
public:
  TrueExpr() : Expr(Kind::True, std::make_unique<I1Type>()) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::True;
  }
};

class FalseExpr : public Expr {
public:
  FalseExpr() : Expr(Kind::False, std::make_unique<I1Type>()) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::False;
  }
};

class UnitExpr : public Expr {
public:
  UnitExpr() : Expr(Kind::Unit, std::make_unique<UnitType>()) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Unit;
  }
};

class WorldExpr : public Expr {
public:
  WorldExpr() : Expr(Kind::World, std::make_unique<WorldType>()) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::World;
  }
};

/* Type is any when it is taken from the context (eg. other if branch) */
class ErrorExpr : public Expr {
public:
  ErrorExpr(Ptr<Type> type) : Expr(Kind::Error, std::move(type)) {}

  inline static bool classof(const Expr *e) {
    return e->getKind() == Kind::Error;
  }
};

/*
  Top level definitions of a program. These are not expressions,
  they only hold one as their body.
*/
class FuncDef {
public:
  FuncDef(std::string name, std::vector<Binding> args, Ptr<Type> ret,
          Ptr<Expr> &&body)
      : _name(std::move(name)), _args(std::move(args)), _ret(std::move(ret)),
        _body(std::move(body)) {}

  inline const std::string &getName(void) const { return _name; }
  inline const std::vector<Binding> &getArgs(void) const { return _args; }
  inline const Type &getRetType(void) const { return *_ret; }
  inline const Ptr<Expr> &getBody(void) const { return _body; }

private:
  std::string _name;
  std::vector<Binding> _args;
  Ptr<Type> _ret;
  Ptr<Expr> _body;
};

class CafDef {
public:
  CafDef(std::string name, Ptr<Type> type, Ptr<Expr> &&body)
      : _name(std::move(name)), _type(std::move(type)), _body(std::move(body)) {
  }

  inline const std::string &getName(void) const { return _name; }
  inline const Type &getType(void) const { return *_type; }
  inline const Ptr<Expr> &getBody(void) const { return _body; }

private:
  std::string _name;
  Ptr<Type> _type;
  Ptr<Expr> _body;
};
} // namespace funcy::hir
