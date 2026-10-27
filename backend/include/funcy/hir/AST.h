#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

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

using ExprPtr = std::unique_ptr<Expr>;

class FuncDefExpr : public Expr {
public:
  FuncDefExpr(std::string name, std::vector<Binding> args, ExprPtr&& body):
    _name(name), _args(args), _body(std::move(body)) {}; 

  inline const std::string &getName(void) { return _name; }
  inline const std::vector<Binding> &getArgs(void) { return _args; }
  inline const ExprPtr &getBody(void) { return _body; }

private:
  std::string _name;
  std::vector<Binding> _args;
  ExprPtr _body;
};

using FuncDefExprPtr = std::unique_ptr<FuncDefExpr>;

class CafDefExpr : public Expr {
public:
  inline const std::string &getName(void) { return _name; }
  inline const std::vector<ExprPtr> &getBody(void) { return _body; }

private:
  std::string _name;
  std::vector<ExprPtr> _body;
};

class FuncRefExpr : public Expr {
public:
  inline const std::string &getFuncName() { return _funcName; }

private:
  std::string _funcName;
};

class CafRefExpr : public Expr {
private:
  inline const std::string &getCafName() { return _cafName; }

public:
  std::string _cafName;
};

class BltRefExpr : public Expr {
public:
  inline const std::string &getBltName(void) { return _bltName; }

private:
  std::string _bltName;
};

class LocRefExpr : public Expr {
public:
  inline const LocId &getLocId(void) { return _loc; }

private:
  LocId _loc;
};

class AppExpr : public Expr {
public:
  inline const FuncRefExpr &getFunc(void) { return _func; }
  inline const std::vector<ExprPtr> &getArgs(void) { return _args; }

private:
  FuncRefExpr _func;
  std::vector<ExprPtr> _args;
};

/*
  Lowkey a syntax sugar for "materialization" of a result.
  Practically in dataflow sense this should be optimized away,
  during compilation we should fold this to simple expression +
  assigmen.
*/
class LetExpr : public Expr {
public:
  inline const Usage &getUsage(void) { return _usage; }
  inline const LocRefExpr &getLocRegExpr(void) { return _loc; }
  inline const ExprPtr &getBindExpr(void) { return _bind; }
  inline const ExprPtr &getBody(void) { return _body; }

private:
  LocRefExpr _loc;
  Usage _usage;
  ExprPtr _bind;
  ExprPtr _body;
};

class IfExpr : public Expr {
public:
  inline const ExprPtr &getCond(void) { return _cond; }
  inline const ExprPtr &getThen(void) { return _then; }
  inline const ExprPtr &getElse(void) { return _else; }

private:
  ExprPtr _cond;
  ExprPtr _then;
  ExprPtr _else;
};

class MatchExpr : public Expr {
public:
  struct Alt {
    std::string _tag;
    std::vector<Binding> _bindings;
    ExprPtr _body;
  };

  inline const ExprPtr &getScrutinee(void) { return _scrutinee; }
  inline const std::vector<Alt> &getAlts(void) { return _alts; }

private:
  /*
  Type checker shall enforce that this expression will return pack
  expression. Maybe good idea for expression class for this?
   */
  ExprPtr _scrutinee;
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