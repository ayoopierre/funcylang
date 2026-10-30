#pragma once

#include <cstdint>
#include <string>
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
    Unit, World, Error
  };
  // clang-format on

  inline Kind getKind() const { return kind; }
  inline const SrcLoc &getSrcLoc() const { return srcLoc; }

  virtual ~Expr() = default;

private:
  Kind kind;
  SrcLoc srcLoc;
};

class FuncDefExpr : public Expr {
public:
  FuncDefExpr(std::string name, std::vector<Binding> args, Ptr<Expr> &&body)
      : _name(name), _args(args), _body(std::move(body)) {}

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
      : _name(name), _body(std::move(body)) {}

  inline const std::string &getName(void) { return _name; }
  inline const Ptr<Expr> &getBody(void) { return _body; }

private:
  std::string _name;
  Ptr<Expr> _body;
};

class FuncRefExpr : public Expr {
public:
  FuncRefExpr(std::string funcName) : _funcName(funcName) {}
  inline const std::string &getFuncName() { return _funcName; }

private:
  std::string _funcName;
};

class CafRefExpr : public Expr {
public:
  CafRefExpr(std::string cafName) : _cafName(cafName) {}
  inline const std::string &getCafName() { return _cafName; }

private:
  std::string _cafName;
};

class BltRefExpr : public Expr {
public:
  BltRefExpr(std::string bltName) : _bltName(bltName) {}
  inline const std::string &getBltName(void) { return _bltName; }

private:
  std::string _bltName;
};

class LocRefExpr : public Expr {
public:
  LocRefExpr(LocId loc) : _loc(loc) {}
  inline const LocId &getLocId(void) { return _loc; }

private:
  LocId _loc;
};

class AppExpr : public Expr {
public:
  AppExpr(Ptr<Expr> &&func, std::vector<Ptr<Expr>> &&args)
      : _func(std::move(func)), _args(std::move(args)) {}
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
      : _loc(std::move(loc)), _bind(std::move(bind)), _body(std::move(body)) {}

  inline const Usage &getUsage(void) { return _usage; }
  inline const Ptr<LocRefExpr> &getLocRegExpr(void) { return _loc; }
  inline const Ptr<Expr> &getBindExpr(void) { return _bind; }
  inline const Ptr<Expr> &getBody(void) { return _body; }

private:
  Ptr<LocRefExpr> _loc;
  Usage _usage;
  Ptr<Expr> _bind;
  Ptr<Expr> _body;
};

class IfExpr : public Expr {
public:
  IfExpr(Ptr<Expr> cond, Ptr<Expr> then, Ptr<Expr> _else)
      : _cond(std::move(cond)), _then(std::move(then)),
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
      : _scrutinee(std::move(scrutinee)), _alts(std::move(alts)) {}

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
private:
  std::string _tag;
  size_t _arity;
};

/*
Add literal expression as intermediate class?
*/
class IntExpr : public Expr {
public:
  inline const int &gerVal(void) { return _val; }

private:
  int _val;
};

class CharExpr : public Expr {
public:
  inline const char &getVal(void) { return _val; }

private:
  char _val;
};

class TrueExpr : public Expr {};
class FalseExpr : public Expr {};
class WorldExpr : public Expr {};
class ErrorExpr : public Expr {};
} // namespace funcy::hir