#pragma once

#include <funcy/utils.hpp>
#include <vector>

namespace funcy::hir {

/*
 Will be used with LLVM RTTI-less casts
*/
class Type {
public:
  enum class Kind { i1, i32, i64, f32, f64, func, tensor };

  inline Kind getKind() const { return kind; };

protected:
  Type(Kind kind) : kind(kind) {};

private:
  Kind kind;
};

#define SIMPLE_TYPES(X)                                                        \
  X(I1, Kind::i1)                                                              \
  X(I32, Kind::i32)                                                            \
  X(I64, Kind::i64)                                                            \
  X(F32, Kind::f32)                                                            \
  X(F64, Kind::f64)

#define DEF_SIMPLE_TYPE(C, e)                                                  \
  class C : Type {                                                             \
  public:                                                                      \
    C() : Type(e) {}                                                           \
    static inline bool classof(const Type *t) { return t->getKind() == e; }    \
  };

SIMPLE_TYPES(DEF_SIMPLE_TYPE);

class Func : Type {
public:
  Func(::std::vector<Type> argTypes, Type retType)
      : Type(Kind::func), argTypes(::std::move(argTypes)), retType(retType) {}

  static inline bool classof(const Type *t) {
    return t->getKind() == Kind::func;
  }

private:
  ::std::vector<Type> argTypes;
  Type retType;
};

class Tensor : Type {
public:
  Tensor(::std::vector<size_t> shape, Type fieldType)
      : Type(Kind::tensor), shape(::std::move(shape)), fieldType(fieldType) {};

private:
  std::vector<size_t> shape;
  Type fieldType;
};
} // namespace funcy::hir