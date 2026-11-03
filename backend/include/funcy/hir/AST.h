#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "funcy/utils.hpp"

namespace funcy::hir {

using LocId = std::uint64_t;

enum class Usage : std::uint8_t { Unused, Maybe, Once, Strict, Lazy };

struct Binding {
  LocId loc;
  Usage usage;
};

struct SrcLoc {
  std::string path;
};

class Expr {
public:
  // clang-format off
  enum class Kind {
    Func, Caf, Blt, Loc, App, Let, If,
    Match, Pack, Int, Char, True, False,
    Unit, World, Error, FuncDef, CafDef
  };
  // clang-format on

  inline Kind getKind() const { return kind; }
  inline const SrcLoc &getSrcLoc() const { return srcLoc; }

  virtual ~Expr() = default;

protected:
  explicit Expr(Kind kind) : kind(kind) {}

private:
  Kind kind;
  SrcLoc srcLoc;
};

class FuncDefExpr : public Expr {
public:
  FuncDefExpr(std::string name, std::vector<Binding> args, Ptr<Expr> &&body)
      : Expr(Kind::FuncDef), _name(std::move(name)), _args(std::move(args)),
        _body(std::move(body)) {}

  inline const std::string &getName(void) { return _name; }
  inline const std::vector<Binding> &getArgs(void) { return _args; }
  inline const Ptr<Expr> &getBody(void) { return _body; }

private:
  std::string _name;
  std::vector<Binding> _args;
  Ptr<Expr> _body;
};

class CafDefExpr : public Expr {
public:
  CafDefExpr(std::string name, Ptr<Expr> &&body)
      : Expr(Kind::CafDef), _name(std::move(name)), _body(std::move(body)) {}

  inline const std::string &getName(void) { return _name; }
  inline const Ptr<Expr> &getBody(void) { return _body; }

private:
  std::string _name;
  Ptr<Expr> _body;
};

class FuncRefExpr : public Expr {
public:
  FuncRefExpr(std::string funcName)
      : Expr(Kind::Func), _funcName(std::move(funcName)) {}
  inline const std::string &getFuncName() { return _funcName; }

private:
  std::string _funcName;
};

class CafRefExpr : public Expr {
public:
  CafRefExpr(std::string cafName)
      : Expr(Kind::Caf), _cafName(std::move(cafName)) {}
  inline const std::string &getCafName() { return _cafName; }

private:
  std::string _cafName;
};

class BltRefExpr : public Expr {
public:
  BltRefExpr(std::string bltName)
      : Expr(Kind::Blt), _bltName(std::move(bltName)) {}
  inline const std::string &getBltName(void) { return _bltName; }

private:
  std::string _bltName;
};

class LocRefExpr : public Expr {
public:
  LocRefExpr(LocId loc) : Expr(Kind::Loc), _loc(loc) {}
  inline const LocId &getLocId(void) { return _loc; }

private:
  LocId _loc;
};

class AppExpr : public Expr {
public:
  AppExpr(Ptr<Expr> &&func, std::vector<Ptr<Expr>> &&args)
      : Expr(Kind::App), _func(std::move(func)), _args(std::move(args)) {}
  inline const Ptr<Expr> &getFunc(void) { return _func; }
  inline const std::vector<Ptr<Expr>> &getArgs(void) { return _args; }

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
  LetExpr(Ptr<LocRefExpr> &&loc, Ptr<Expr> &&bind, Ptr<Expr> &&body)
      : Expr(Kind::Let), _loc(std::move(loc)), _bind(std::move(bind)),
        _body(std::move(body)) {}

  LetExpr(Binding loc, Ptr<Expr> &&bind, Ptr<Expr> &&body)
      : Expr(Kind::Let), _loc(std::make_unique<LocRefExpr>(loc.loc)),
        _usage(loc.usage), _bind(std::move(bind)), _body(std::move(body)) {}

  inline const Usage &getUsage(void) { return _usage; }
  inline const Ptr<LocRefExpr> &getLocRegExpr(void) { return _loc; }
  inline const Ptr<Expr> &getBindExpr(void) { return _bind; }
  inline const Ptr<Expr> &getBody(void) { return _body; }

private:
  Ptr<LocRefExpr> _loc;
  Usage _usage = Usage::Lazy;
  Ptr<Expr> _bind;
  Ptr<Expr> _body;
};

class IfExpr : public Expr {
public:
  IfExpr(Ptr<Expr> cond, Ptr<Expr> then, Ptr<Expr> _else)
      : Expr(Kind::If), _cond(std::move(cond)), _then(std::move(then)),
        _else(std::move(_else)) {}

  inline const Ptr<Expr> &getCond(void) { return _cond; }
  inline const Ptr<Expr> &getThen(void) { return _then; }
  inline const Ptr<Expr> &getElse(void) { return _else; }

private:
  Ptr<Expr> _cond;
  Ptr<Expr> _then;
  Ptr<Expr> _else;
};

class MatchExpr : public Expr {
public:
  struct Alt {
    std::string _tag;
    std::vector<Binding> _bindings;
    Ptr<Expr> _body;
  };

  MatchExpr(Ptr<Expr> scrutinee, std::vector<Alt> alts)
      : Expr(Kind::Match), _scrutinee(std::move(scrutinee)),
        _alts(std::move(alts)) {}

  inline const Ptr<Expr> &getScrutinee(void) { return _scrutinee; }
  inline const std::vector<Alt> &getAlts(void) { return _alts; }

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
  PackExpr(std::string tag, std::uint64_t arity)
      : Expr(Kind::Pack), _tag(std::move(tag)), _arity(arity) {}

  inline const std::string &getTag(void) { return _tag; }
  inline std::uint64_t getArity(void) { return _arity; }

private:
  std::string _tag;
  std::uint64_t _arity;
};

/*
Add literal expression as intermediate class?
*/
class IntExpr : public Expr {
public:
  IntExpr(int val) : Expr(Kind::Int), _val(val) {}
  inline const int &getVal(void) { return _val; }

private:
  int _val;
};

class CharExpr : public Expr {
public:
  CharExpr(char val) : Expr(Kind::Char), _val(val) {}
  inline const char &getVal(void) { return _val; }

private:
  char _val;
};

class TrueExpr : public Expr {
public:
  TrueExpr() : Expr(Kind::True) {}
};

class FalseExpr : public Expr {
public:
  FalseExpr() : Expr(Kind::False) {}
};

class UnitExpr : public Expr {
public:
  UnitExpr() : Expr(Kind::Unit) {}
};

class WorldExpr : public Expr {
public:
  WorldExpr() : Expr(Kind::World) {}
};

class ErrorExpr : public Expr {
public:
  ErrorExpr() : Expr(Kind::Error) {}
};
} // namespace funcy::hir