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

class FuncExpr : Expr {
public:
private:
  std::string name;
  std::vector<Binding> args;
  std::vector<ExprPtr> body;
};

class CafExpr {
public:
private:
  std::string name;
  std::vector<ExprPtr> body;
};
} // namespace funcy::hir