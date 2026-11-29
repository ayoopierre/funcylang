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
    AnyType,
    UnitType,
    WorldType,
    PackType,
    I1Type,
    I8Type,
    I32Type,
    I64Type,
    F32Type,
    F64Type,
    FuncType,
    TensorType
  };

  inline Kind getKind() const { return kind; };

  virtual ~Type() = default;

protected:
  Type(Kind kind) : kind(kind) {};

private:
  Kind kind;
};

#define SIMPLE_TYPES(X)                                                        \
  X(AnyType, Kind::AnyType)                                                    \
  X(UnitType, Kind::UnitType)                                                  \
  X(WorldType, Kind::WorldType)                                                \
  X(PackType, Kind::PackType)                                                  \
  X(I1Type, Kind::I1Type)                                                      \
  X(I8Type, Kind::I8Type)                                                      \
  X(I32Type, Kind::I32Type)                                                    \
  X(I64Type, Kind::I64Type)                                                    \
  X(F32Type, Kind::F32Type)                                                    \
  X(F64Type, Kind::F64Type)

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
      : Type(Kind::FuncType), argTypes(::std::move(argTypes)),
        retType(::std::move(retType)) {}

  static inline bool classof(const Type *t) {
    return t->getKind() == Kind::FuncType;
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
      : Type(Kind::TensorType), shape(::std::move(shape)),
        fieldType(::std::move(fieldType)) {};

  static inline bool classof(const Type *t) {
    return t->getKind() == Kind::TensorType;
  }

  inline const ::std::vector<::std::int64_t> &getShape() const { return shape; }
  inline const Type &getFieldType() const { return *fieldType; }

private:
  ::std::vector<::std::int64_t> shape;
  Ptr<Type> fieldType;
};
} // namespace funcy::hir