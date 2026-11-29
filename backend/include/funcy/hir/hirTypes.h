#pragma once

#include <cstdint>
#include <funcy/utils.hpp>
#include <vector>

namespace funcy::hir {

/*
 Will be used with LLVM RTTI-less casts
*/
class Type {
public:
  enum class Kind {
    Any,
    Unit,
    World,
    Pack,
    I1,
    I8,
    I32,
    I64,
    F32,
    F64,
    Func,
    Tensor
  };

  inline Kind getKind() const { return kind; };

  /* Same names as used in the JSON HIR format */
  inline const char *getName() const {
    switch (kind) {
    case Kind::Any:    return "any";
    case Kind::Unit:   return "unit";
    case Kind::World:  return "world";
    case Kind::Pack:   return "pack";
    case Kind::I1:     return "i1";
    case Kind::I8:     return "i8";
    case Kind::I32:    return "i32";
    case Kind::I64:    return "i64";
    case Kind::F32:    return "f32";
    case Kind::F64:    return "f64";
    case Kind::Func:   return "function";
    case Kind::Tensor: return "tensor";
    }
    return "<invalid>";
  }

  virtual ~Type() = default;

protected:
  Type(Kind kind) : kind(kind) {};

private:
  Kind kind;
};

#define SIMPLE_TYPES(X)                                                        \
  X(AnyType, Kind::Any)                                                        \
  X(UnitType, Kind::Unit)                                                      \
  X(WorldType, Kind::World)                                                    \
  X(PackType, Kind::Pack)                                                      \
  X(I1Type, Kind::I1)                                                          \
  X(I8Type, Kind::I8)                                                          \
  X(I32Type, Kind::I32)                                                        \
  X(I64Type, Kind::I64)                                                        \
  X(F32Type, Kind::F32)                                                        \
  X(F64Type, Kind::F64)

#define DEF_SIMPLE_TYPE(C, e)                                                  \
  class C : public Type {                                                      \
  public:                                                                      \
    C() : Type(e) {}                                                           \
    static inline bool classof(const Type *t) { return t->getKind() == e; }    \
  };

SIMPLE_TYPES(DEF_SIMPLE_TYPE);

class FuncType : public Type {
public:
  FuncType(::std::vector<Ptr<Type>> argTypes, Ptr<Type> retType)
      : Type(Kind::Func), argTypes(::std::move(argTypes)),
        retType(::std::move(retType)) {}

  static inline bool classof(const Type *t) {
    return t->getKind() == Kind::Func;
  }

  inline const ::std::vector<Ptr<Type>> &getArgTypes() const {
    return argTypes;
  }
  inline const Type &getRetType() const { return *retType; }

private:
  ::std::vector<Ptr<Type>> argTypes;
  Ptr<Type> retType;
};

class Tensor : public Type {
public:
  Tensor(::std::vector<::std::int64_t> shape, Ptr<Type> fieldType)
      : Type(Kind::Tensor), shape(::std::move(shape)),
        fieldType(::std::move(fieldType)) {};

  static inline bool classof(const Type *t) {
    return t->getKind() == Kind::Tensor;
  }

  inline const ::std::vector<::std::int64_t> &getShape() const { return shape; }
  inline const Type &getFieldType() const { return *fieldType; }

private:
  ::std::vector<::std::int64_t> shape;
  Ptr<Type> fieldType;
};
} // namespace funcy::hir