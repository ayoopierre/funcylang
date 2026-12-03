#include <funcy/conversions/hirToFuncy.h>

#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>
#include <funcy/hir/ExprVisitor.h>

#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <mlir/IR/Builders.h>
#include <mlir/IR/Diagnostics.h>
#include <mlir/IR/Verifier.h>

namespace funcy {
funcyd::Usage toUsage(hir::Usage u) {
  switch (u) {
  case hir::Usage::Unused:
    return funcyd::Usage::Unused;
  case hir::Usage::Maybe:
    return funcyd::Usage::Maybe;
  case hir::Usage::Once:
    return funcyd::Usage::Once;
  case hir::Usage::Strict:
    return funcyd::Usage::Strict;
  case hir::Usage::Lazy:
    return funcyd::Usage::Lazy;
  }

  llvm_unreachable("unknown hir::Usage");
}

class HirImporter
    : public hir::ExprVisitor<HirImporter, ::llvm::FailureOr<::mlir::Value>> {
public:
  HirImporter(::mlir::MLIRContext &ctx, ::llvm::StringRef filename)
      : ctx(ctx), builder(&ctx),
        fileLoc(::mlir::FileLineColLoc::get(&ctx, filename, 0, 0)) {}

  ::mlir::OwningOpRef<::mlir::ModuleOp> run(const hir::Program &program) {
    ::mlir::OwningOpRef<::mlir::ModuleOp> module =
        ::mlir::ModuleOp::create(fileLoc);
    builder.setInsertionPointToEnd(module->getBody());

    for (const std::unique_ptr<hir::FuncDef> &f : program.funcs) {
      if (::mlir::failed(importFunc(*f)))
        return nullptr;
    }

    return nullptr;
  }

/*
  Declare visitors for all possible expressions. The only
  diffrence to the hir::HirDumper visitor is that we return
  SSA ::mlir::Value upwards from all expressions. Those have
  to be used to form appropriate MLIR operations.
*/
#define HIR_EXPR(K, C)                                                         \
  ::llvm::FailureOr<::mlir::Value> visit_impl(const hir::C &e);
#include <funcy/hir/hirExprs.h>

#define HIR_BLT(C)                                                             \
  ::llvm::FailureOr<::mlir::Value> hirBltTo_##C(                               \
      const std::vector<Ptr<hir::Expr>> &args);
#include <funcy/conversions/hirToFuncyBltMap.h>

private:
  ::mlir::Type fromHirType(const hir::Type &type) {
    switch (type.getKind()) {
    case hir::Type::Kind::I1:
      return builder.getI1Type();
    case hir::Type::Kind::I8:
      return builder.getI8Type();
    case hir::Type::Kind::I32:
      return builder.getI32Type();
    case hir::Type::Kind::I64:
      return builder.getI64Type();
    case hir::Type::Kind::F32:
      return builder.getF32Type();
    case hir::Type::Kind::F64:
      return builder.getF64Type();
    case hir::Type::Kind::Any:
      return funcyd::AnyType::get(&ctx);
    case hir::Type::Kind::Unit:
      return funcyd::UnitType::get(&ctx);
    case hir::Type::Kind::World:
      return funcyd::WorldType::get(&ctx);
    case hir::Type::Kind::Pack:
      llvm_unreachable("pack type not implemented");
    case hir::Type::Kind::Func: {
      const hir::FuncType &funcType = static_cast<const hir::FuncType &>(type);
      return builder.getFunctionType(
          ::llvm::map_to_vector(
              funcType.getArgTypes(),
              [this](const Ptr<hir::Type> &t) { return fromHirType(*t); }),
          fromHirType(funcType.getRetType()));
    }
    case hir::Type::Kind::Tensor: {
      const hir::Tensor &tensorType = static_cast<const hir::Tensor &>(type);
      return ::mlir::RankedTensorType::get(
          tensorType.getShape(), fromHirType(tensorType.getFieldType()));
    }
    }

    llvm_unreachable("Unknown HIR type");
  }

  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>>
  toMlirValue(const std::vector<Ptr<hir::Expr>> &vs) {
    auto mapped = ::llvm::map_to_vector(
        vs, [&](const Ptr<hir::Expr> &v) { return visit(*v); });

    if (::llvm::any_of(mapped, [](const ::llvm::FailureOr<::mlir::Value> &r) {
          return ::llvm::failed(r);
        }))
      return ::llvm::LogicalResult::failure();

    return ::llvm::map_to_vector(
        mapped, [](const ::llvm::FailureOr<::mlir::Value> &v) { return *v; });
  }

  ::mlir::LogicalResult importFunc(const hir::FuncDef &func) {
    const auto &args = func.getArgs();
    const auto &ret = func.getRetType();
    const auto &name = func.getName();
    const auto &body = func.getBody();

    ::mlir::Type mlirRet = fromHirType(ret);
    ::llvm::SmallVector<::mlir::Type> mlirArgs;
    mlirArgs.reserve(args.size());

    for (const auto &arg : args)
      mlirArgs.push_back(fromHirType(*arg.type));

    auto functionOp = ::mlir::func::FuncOp::create(
        builder, builder.getUnknownLoc(), name,
        ::mlir::FunctionType::get(&ctx, mlirArgs, mlirRet));

    ::mlir::Block *functionBody = functionOp.addEntryBlock();

    /* Insertion guard will reset insertion point when exiting scope */
    {
      auto insertionGuard = ::mlir::OpBuilder::InsertionGuard(builder);
      builder.setInsertionPointToStart(functionBody);

      /* In our case function body is essentially single complex expression */
      auto ret = visit(*body);

      if (!llvm::succeeded(ret)) {
        return ::mlir::emitError(builder.getUnknownLoc());
      }

      /* We have expression assosiated ::mlir::Value - emit builtin return (dont
       * need instance later) */
      ::mlir::func::ReturnOp::create(builder, builder.getUnknownLoc(), {*ret});
    }

    return ::mlir::LogicalResult::success();
  }

  ::mlir::LogicalResult importCaf(const hir::CafDef *caf) {
    /*
      For CAFs to work we need to define ABI. From MLIR perspective
      this should be a thunk - refrence to in memory object representation,
      a accesor function, and calbulation function. Accessor should access
      in singleton like manner - on first access firce calculation expression
      and on successive calls should siply return cached value. This however
      requires runtime support.
    */
    (void)caf;
    llvm_unreachable("Caf materialization not done yet");
  }

  ::llvm::FailureOr<::mlir::Value>
  handleFunctionApplication(const hir::FuncRefExpr &funcRefExpr,
                            const std::vector<Ptr<hir::Expr>> &args);

  ::llvm::FailureOr<::mlir::Value>
  handleBuiltinApplication(const hir::BltRefExpr &funcRefExpr,
                           const std::vector<Ptr<hir::Expr>> &args);

  ::llvm::FailureOr<::mlir::Value>
  handleClosureApplication(const hir::LocRefExpr &locRefExpr,
                           const std::vector<Ptr<hir::Expr>> &args);

  ::mlir::MLIRContext &ctx;
  ::mlir::OpBuilder builder;
  ::mlir::Location fileLoc;
  ::mlir::Type valueType; // !funcy.value, created once
  ::llvm::DenseMap<hir::LocId, ::mlir::Value> locsByLocId;
  ::llvm::DenseMap<::llvm::StringRef, ::mlir::func::FuncOp> funcByName;
};

// #define HIR_EXPR(K, C) \
//   ::llvm::FailureOr<::mlir::Value> HirImporter::visit_impl(const hir::C &c) {
//   \
//     llvm_unreachable(#C " not implemented"); \
//   }
// #include <funcy/hir/hirExprs.h>

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::FuncRefExpr &funcRefExpr) {
  /*
    The function call needs to refrence a function and operands.
    Therefore we don't need to lower the function refrence itself.
  */
  (void)funcRefExpr;
  llvm_unreachable("Function refrence node should not be refrence directly");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::CafRefExpr &cafRefExpr) {
  llvm_unreachable("not implemented");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::BltRefExpr &bltRefExpr) {
  llvm_unreachable("not implement");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::LocRefExpr &locRefExpr) {
  return locsByLocId[locRefExpr.getLocId()];
}

::llvm::FailureOr<::mlir::Value> HirImporter::handleFunctionApplication(
    const hir::FuncRefExpr &funcRefExpr,
    const std::vector<Ptr<hir::Expr>> &args) {
  /*
    Handle closure and function call paths. We omit type assertions
    since it should already be done.
  */
  const auto &funcType =
      static_cast<const hir::FuncType &>(funcRefExpr.getType());
  const auto &mlirSigType = fromHirType(funcRefExpr.getType());
  const ::mlir::FunctionType &mlirFuncType =
      static_cast<const ::mlir::FunctionType &>(mlirSigType);

  auto mappedArgs = toMlirValue(args);

  if (::llvm::failed(mappedArgs))
    return llvm::LogicalResult::failure();

  if (args.size() != funcType.getArgTypes().size()) {
    /*
      Handle creation of a closure object. We need to
      match already bound variables adn remove them from
      the arg list.
    */

    auto closureObj = funcyd::funcyClosureCreateOp::create(
        builder, builder.getUnknownLoc(),
        {funcyd::ClosureType::get(&ctx, mlirFuncType)}, *mappedArgs,
        {::mlir::FlatSymbolRefAttr::get(
            builder.getStringAttr(funcRefExpr.getFuncName()))});

    return *closureObj->getResults().begin();
  } else {
    /* Handle saturated call */
    auto callOp = ::mlir::func::CallOp::create(
        builder, builder.getUnknownLoc(), funcRefExpr.getFuncName(),
        {fromHirType(funcType.getRetType())}, *mappedArgs);

    return *callOp->getResults().begin();
  }
}

::llvm::FailureOr<::mlir::Value>
HirImporter::handleBuiltinApplication(const hir::BltRefExpr &funcRefExpr,
                                      const std::vector<Ptr<hir::Expr>> &args) {
  /*
    We do hold assumption on saturated builtin calls. We essentially
    need mapping between builtin names and their implementations. We may use X
    macro based solution to dynamically create string based dispatch to lowering
    routines. We may use same X macro method for declarations.
  */
  using BltHandler = ::llvm::FailureOr<::mlir::Value> (HirImporter::*)(
      const std::vector<Ptr<hir::Expr>> &);
  BltHandler handler =
      ::llvm::StringSwitch<BltHandler>(funcRefExpr.getBltName())
#define HIR_BLT(C) .Case(#C, &HirImporter::hirBltTo_##C)
#include <funcy/conversions/hirToFuncyBltMap.h>
          .Default(nullptr);
  if (!handler)
    return ::llvm::LogicalResult::failure();
  return (this->*handler)(args); // or std::invoke(h, this, args)
}

::llvm::FailureOr<::mlir::Value>
HirImporter::handleClosureApplication(const hir::LocRefExpr &locRefExpr,
                                      const std::vector<Ptr<hir::Expr>> &args) {
  llvm_unreachable("tmp");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::AppExpr &appExpr) {
  /*
    Implementation may have couple paths. First based on:
    1. Is this a starurated or partial application?
    2. Do we apply a builtin or actual function?
    3. If refrenced callable is a loc expression,
    it has to be application to a closure.
    The question that may remain is that, why would we even
    need saturated call of a builtin? Type infernece shall
    work anyway.
  */
  const auto &funcRef = appExpr.getFunc();
  const auto &args = appExpr.getArgs();
  switch (funcRef->getKind()) {
  case hir::Expr::Kind::Func:
    return handleFunctionApplication(
        static_cast<const hir::FuncRefExpr &>(*funcRef), args);
  case hir::Expr::Kind::Blt:
    return handleBuiltinApplication(
        static_cast<const hir::BltRefExpr &>(*funcRef), args);
  case hir::Expr::Kind::Loc:
    return handleClosureApplication(
        static_cast<const hir::LocRefExpr &>(*funcRef), args);
  default:
    break;
  }

  llvm_unreachable("Unexpected expression refrence as callee");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::LetExpr &letExpr) {
  llvm_unreachable("not implemneted");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::IfExpr &ifExpr) {
  llvm_unreachable("not implemented");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::MatchExpr &matchExpr) {
  llvm_unreachable("not implemented");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::PackExpr &packExpr) {
  llvm_unreachable("not implemented");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::IntExpr &intExpr) {
  llvm_unreachable("not implemented");
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::CharExpr &charExpr) {
  llvm_unreachable("not implemented");
}

#define HIR_BLT(C)                                                             \
  ::llvm::FailureOr<::mlir::Value> HirImporter::hirBltTo_##C(                  \
      const std::vector<Ptr<hir::Expr>> &args) {                               \
    llvm_unreachable("not implemented");                                       \
  }
#include <funcy/conversions/hirToFuncyBltMap.h>
} // namespace funcy