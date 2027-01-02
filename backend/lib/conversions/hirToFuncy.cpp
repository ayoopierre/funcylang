#include <funcy/conversions/hirToFuncy.h>

#include <funcy/dialects/funcy/funcyAttrs.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>
#include <funcy/dialects/funcy/funcyTypes.h>
#include <funcy/hir/ExprVisitor.h>

#include <llvm/ADT/APInt.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringMap.h>
#include <llvm/ADT/StringSwitch.h>
#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/SCF/IR/SCF.h>
#include <mlir/IR/Builders.h>
#include <mlir/IR/BuiltinAttributes.h>
#include <mlir/IR/Diagnostics.h>

namespace funcy {
namespace {

constexpr ::llvm::StringLiteral kUsageAttrName = "funcy.usage";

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

    /* Each symbol is forward declared for cross-refrences */
    for (const Ptr<hir::FuncDef> &f : program.funcs)
      declareFunc(*f);
    for (const Ptr<hir::CafDef> &c : program.cafs)
      declareCaf(*c);

    for (const Ptr<hir::FuncDef> &f : program.funcs)
      if (::mlir::failed(importFuncBody(*f)))
        return nullptr;
    for (const Ptr<hir::CafDef> &c : program.cafs)
      if (::mlir::failed(importCafBody(*c)))
        return nullptr;

    return module;
  }

/*
  Declare visitors for all possible expressions. Every visitor returns
  the SSA ::mlir::Value holding the value of the expression.
*/
#define HIR_EXPR(K, C)                                                         \
  ::llvm::FailureOr<::mlir::Value> visit_impl(const hir::C &e);
#include <funcy/hir/hirExprs.h>

private:
  using BltHandler =
      ::llvm::FailureOr<::mlir::Value> (HirImporter::*)(const hir::AppExpr &);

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
      return funcyd::PackType::get(&ctx);
    case hir::Type::Kind::Func:
      return funcyd::ClosureType::get(
          &ctx, fromHirSignature(static_cast<const hir::FuncType &>(type)));
    case hir::Type::Kind::Tensor: {
      const auto &tensorType = static_cast<const hir::Tensor &>(type);
      return ::mlir::RankedTensorType::get(
          tensorType.getShape(), fromHirType(tensorType.getFieldType()));
    }
    }

    llvm_unreachable("Unknown HIR type");
  }

  /* Signature of a function or closure: arguments and result are values */
  ::mlir::FunctionType fromHirSignature(const hir::FuncType &funcType) {
    ::llvm::SmallVector<::mlir::Type> args = ::llvm::map_to_vector(
        funcType.getArgTypes(),
        [this](const Ptr<hir::Type> &t) { return fromHirType(*t); });
    return builder.getFunctionType(args, fromHirType(funcType.getRetType()));
  }

  /*
    Source location given by the frontend, or just the name of
    the HIR file when the expression does not have one.
  */
  ::mlir::Location loc(const hir::Expr &e) {
    const hir::SrcLoc &src = e.getSrcLoc();
    if (src.path.empty())
      return fileLoc;
    return ::mlir::FileLineColLoc::get(&ctx, src.path, src.line, src.col);
  }

  funcyd::UsageAttr usageAttr(hir::Usage usage) {
    return funcyd::UsageAttr::get(&ctx, toUsage(usage));
  }

  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>>
  visitAll(const std::vector<Ptr<hir::Expr>> &exprs) {
    ::llvm::SmallVector<::mlir::Value> values;
    values.reserve(exprs.size());
    for (const Ptr<hir::Expr> &e : exprs) {
      ::llvm::FailureOr<::mlir::Value> v = visit(*e);
      if (::mlir::failed(v))
        return ::mlir::failure();
      values.push_back(*v);
    }
    return values;
  }

  /*
    We track the expected type from calling context and visit
    with expectation. We may have such expectation for instance
    when performing a saturated function call (function return
    type has to agree with function body expression type). This
    requires however a special care when we get AnyType from some
    contexts. In that cases we insert cast op to ensure type match.
    In later pass we will establish if cast is possible - but that
    remain in CastOp logic.
  */
  ::llvm::FailureOr<::mlir::Value> visitExpecting(const hir::Expr &e,
                                                  ::mlir::Type expected) {
    ::mlir::Type saved = expectedType;
    expectedType = expected;
    ::llvm::FailureOr<::mlir::Value> v = visit(e);
    expectedType = saved;

    if (::mlir::failed(v) || v->getType() == expected)
      return v;

    if (::llvm::isa<funcyd::AnyType>(v->getType()))
      return funcyd::funcyCastOp::create(builder, loc(e), expected, *v,
                                         ::mlir::TypeAttr::get(expected))
          .getResult();

    return ::mlir::emitError(loc(e))
           << "expression of type " << v->getType() << " used where "
           << expected << " is expected";
  }

  void declareFunc(const hir::FuncDef &func) {
    ::llvm::SmallVector<::mlir::Type> args =
        ::llvm::map_to_vector(func.getArgs(), [this](const hir::Binding &b) {
          return fromHirType(*b.type);
        });
    ::mlir::FunctionType sig =
        builder.getFunctionType(args, fromHirType(func.getRetType()));

    /* Make sure to store binding infomration as attributes (one per arg) */
    auto funcOp =
        ::mlir::func::FuncOp::create(builder, fileLoc, func.getName(), sig);
    for (auto [idx, arg] : ::llvm::enumerate(func.getArgs()))
      funcOp.setArgAttr(idx, kUsageAttrName, usageAttr(arg.usage));

    funcByName[func.getName()] = funcOp;
  }

  void declareCaf(const hir::CafDef &caf) {
    cafByName[caf.getName()] = funcyd::funcyCafOp::create(
        builder, fileLoc, caf.getName(), fromHirType(caf.getType()));
  }

  /*
    After function was declared we materialize its body. In
    our case this is a single expression from AST node body
    and a return op.
  */
  ::mlir::LogicalResult importFuncBody(const hir::FuncDef &func) {
    ::mlir::func::FuncOp funcOp = funcByName.lookup(func.getName());
    ::mlir::Block *entry = funcOp.addEntryBlock();

    for (auto [arg, value] :
         ::llvm::zip_equal(func.getArgs(), entry->getArguments()))
      locsByLocId[arg.loc] = value;

    ::mlir::OpBuilder::InsertionGuard guard(builder);
    builder.setInsertionPointToStart(entry);

    ::llvm::FailureOr<::mlir::Value> ret =
        visitExpecting(*func.getBody(), funcOp.getFunctionType().getResult(0));
    if (::mlir::failed(ret))
      return ::mlir::failure();

    ::mlir::func::ReturnOp::create(builder, fileLoc, ::mlir::ValueRange{*ret});
    return ::mlir::success();
  }

  /*
    A CAF is a global value. Its evaluate-once semantics (an updatable thunk
    in runtime memory) are introduced later by a runtime lowering pass.
  */
  ::mlir::LogicalResult importCafBody(const hir::CafDef &caf) {
    funcyd::funcyCafOp cafOp = cafByName.lookup(caf.getName());

    ::mlir::OpBuilder::InsertionGuard guard(builder);
    builder.createBlock(&cafOp.getBody());

    ::llvm::FailureOr<::mlir::Value> value =
        visitExpecting(*caf.getBody(), cafOp.getType());
    if (::mlir::failed(value))
      return ::mlir::failure();

    funcyd::funcyYieldOp::create(builder, fileLoc, *value);
    return ::mlir::success();
  }

  ::llvm::FailureOr<::mlir::Value>
  handleFunctionApplication(const hir::FuncRefExpr &funcRef,
                            const hir::AppExpr &app);

  ::llvm::FailureOr<::mlir::Value>
  handleBuiltinApplication(const hir::BltRefExpr &bltRef,
                           const hir::AppExpr &app);

  ::llvm::FailureOr<::mlir::Value>
  handlePackApplication(const hir::PackExpr &packRef, const hir::AppExpr &app);

  ::llvm::FailureOr<::mlir::Value>
  handleClosureApplication(const hir::Expr &callee, const hir::AppExpr &app);

  /* Visit the builtin operands, checking the saturated arity first */
  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>>
  visitOperands(const hir::AppExpr &app, size_t arity) {
    if (app.getArgs().size() != arity)
      return ::mlir::emitError(loc(app))
             << "builtin expects " << arity << " operands, got "
             << app.getArgs().size();
    return visitAll(app.getArgs());
  }

  template <class OpT>
  ::llvm::FailureOr<::mlir::Value> emitUnary(const hir::AppExpr &app) {
    ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
        visitOperands(app, 1);
    if (::mlir::failed(ops))
      return ::mlir::failure();
    return OpT::create(builder, loc(app), fromHirType(app.getType()), (*ops)[0])
        .getResult();
  }

  template <class OpT>
  ::llvm::FailureOr<::mlir::Value> emitBinary(const hir::AppExpr &app) {
    ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
        visitOperands(app, 2);
    if (::mlir::failed(ops))
      return ::mlir::failure();
    return OpT::create(builder, loc(app), fromHirType(app.getType()), (*ops)[0],
                       (*ops)[1])
        .getResult();
  }

/* Builtins needing more than operands and a result type */
#define HIR_BLT_CUSTOM(N, H)                                                   \
  ::llvm::FailureOr<::mlir::Value> hirBlt_##H(const hir::AppExpr &app);
#include <funcy/conversions/hirToFuncyBltMap.h>

  ::mlir::MLIRContext &ctx;
  ::mlir::OpBuilder builder;
  ::mlir::Location fileLoc;
  /* Type required by the enclosing context, used by untyped `error` */
  ::mlir::Type expectedType;
  ::llvm::DenseMap<hir::LocId, ::mlir::Value> locsByLocId;
  ::llvm::StringMap<::mlir::func::FuncOp> funcByName;
  ::llvm::StringMap<funcyd::funcyCafOp> cafByName;
};

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::FuncRefExpr &funcRefExpr) {
  /*
    We translate normal function refrence to closure with no
    bound args. This will simplify calling later (basically
    we will have app expr which refrences closure SSA)
  */
  return funcyd::funcyClosureCreateOp::create(
             builder, loc(funcRefExpr), fromHirType(funcRefExpr.getType()),
             funcRefExpr.getFuncName(), ::mlir::ValueRange{})
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::CafRefExpr &cafRefExpr) {
  /* Refrence CAF - handled by runtime mostly */
  return funcyd::funcyCafRefOp::create(builder, loc(cafRefExpr),
                                       fromHirType(cafRefExpr.getType()),
                                       cafRefExpr.getCafName())
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::BltRefExpr &bltRefExpr) {
  /*
    Perhaps this limitation is stupid and should be
    the same as normal function ref? In this case
    programmer may wrap builtin in own function?
  */
  return ::mlir::emitError(loc(bltRefExpr))
         << "builtin '" << bltRefExpr.getBltName()
         << "' must be applied (builtins are always saturated)";
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::LocRefExpr &locRefExpr) {
  auto it = locsByLocId.find(locRefExpr.getLocId());
  if (it == locsByLocId.end())
    return ::mlir::emitError(loc(locRefExpr))
           << "reference to unbound loc " << locRefExpr.getLocId();
  return it->second;
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::AppExpr &appExpr) {
  /*
    Known callees are handled directly. Any other callee
    evaluates to a closure value.
  */
  const hir::Expr &callee = *appExpr.getFunc();
  switch (callee.getKind()) {
  case hir::Expr::Kind::Func:
    return handleFunctionApplication(
        static_cast<const hir::FuncRefExpr &>(callee), appExpr);
  case hir::Expr::Kind::Blt:
    return handleBuiltinApplication(
        static_cast<const hir::BltRefExpr &>(callee), appExpr);
  case hir::Expr::Kind::Pack:
    return handlePackApplication(static_cast<const hir::PackExpr &>(callee),
                                 appExpr);
  default:
    return handleClosureApplication(callee, appExpr);
  }
}

::llvm::FailureOr<::mlir::Value>
HirImporter::handleFunctionApplication(const hir::FuncRefExpr &funcRef,
                                       const hir::AppExpr &app) {
  ::mlir::func::FuncOp callee = funcByName.lookup(funcRef.getFuncName());
  if (!callee)
    return ::mlir::emitError(loc(app))
           << "call to unknown function '" << funcRef.getFuncName() << "'";

  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> args =
      visitAll(app.getArgs());
  if (::mlir::failed(args))
    return ::mlir::failure();

  const unsigned arity = callee.getFunctionType().getNumInputs();

  if (args->size() < arity) {
    /*
      Partial application: capture the given arguments. The result type is
      the closure over the remaining arguments, which HIR gives as the type
      of the application itself.
    */
    return funcyd::funcyClosureCreateOp::create(builder, loc(app),
                                                fromHirType(app.getType()),
                                                funcRef.getFuncName(), *args)
        .getResult();
  }

  if (args->size() > arity)
    return ::mlir::emitError(loc(app))
           << "oversaturated call to '" << funcRef.getFuncName() << "'";

  /* Saturated, known call - always single result */
  return ::mlir::func::CallOp::create(builder, loc(app), callee, *args)
      .getResult(0);
}

::llvm::FailureOr<::mlir::Value>
HirImporter::handleBuiltinApplication(const hir::BltRefExpr &bltRef,
                                      const hir::AppExpr &app) {
  /*
    Builtins are always saturated. The switch only selects a member
    function pointer; the selected handler is invoked once, on `this`.
    The handler selection in string switch is done due to the fact that
    .Case(Str, Val) when adding cases, will evaluate every Val. This
    way we select appropriate handler and visit once.
  */
  BltHandler handler = ::llvm::StringSwitch<BltHandler>(bltRef.getBltName())
#define HIR_BLT_UNARY(N, Op) .Case(#N, &HirImporter::emitUnary<funcyd::Op>)
#define HIR_BLT_BINARY(N, Op) .Case(#N, &HirImporter::emitBinary<funcyd::Op>)
#define HIR_BLT_CUSTOM(N, H) .Case(#N, &HirImporter::hirBlt_##H)
#include <funcy/conversions/hirToFuncyBltMap.h>
                           .Default(nullptr);

  if (!handler)
    return ::mlir::emitError(loc(app))
           << "unknown builtin '" << bltRef.getBltName() << "'";

  return (this->*handler)(app);
}

::llvm::FailureOr<::mlir::Value>
HirImporter::handlePackApplication(const hir::PackExpr &packRef,
                                   const hir::AppExpr &app) {
  if (app.getArgs().size() != packRef.getArity())
    return ::mlir::emitError(loc(app))
           << "constructor with tag " << packRef.getTag() << " expects "
           << packRef.getArity() << " fields, got " << app.getArgs().size();

  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> fields =
      visitAll(app.getArgs());
  if (::mlir::failed(fields))
    return ::mlir::failure();

  return funcyd::funcyPackOp::create(builder, loc(app),
                                     funcyd::PackType::get(&ctx),
                                     packRef.getTag(), *fields)
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::handleClosureApplication(const hir::Expr &callee,
                                      const hir::AppExpr &app) {
  ::llvm::FailureOr<::mlir::Value> closure = visit(callee);
  if (::mlir::failed(closure))
    return ::mlir::failure();

  auto closureType = ::llvm::dyn_cast<funcyd::ClosureType>(closure->getType());
  if (!closureType)
    return ::mlir::emitError(loc(app))
           << "callee of type " << closure->getType() << " is not callable";

  if (app.getArgs().size() != closureType.getSignature().getNumInputs())
    return ::mlir::emitError(loc(app))
           << "partial application of a closure value is not supported yet";

  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> args =
      visitAll(app.getArgs());
  if (::mlir::failed(args))
    return ::mlir::failure();

  return funcyd::funcyClosureAppOp::create(
             builder, loc(app), fromHirType(app.getType()), *closure, *args)
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::hirBlt_PutChar(const hir::AppExpr &app) {
  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
      visitOperands(app, 2);
  if (::mlir::failed(ops))
    return ::mlir::failure();
  return funcyd::funcyPutCharOp::create(builder, loc(app),
                                        fromHirType(app.getType()), (*ops)[0],
                                        (*ops)[1])
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::hirBlt_Cast(const hir::AppExpr &app) {
  /* The cast target is the result type of this use */
  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
      visitOperands(app, 1);
  if (::mlir::failed(ops))
    return ::mlir::failure();
  ::mlir::Type resultType = fromHirType(app.getType());
  return funcyd::funcyCastOp::create(builder, loc(app), resultType, (*ops)[0],
                                     ::mlir::TypeAttr::get(resultType))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::hirBlt_Reshape(const hir::AppExpr &app) {
  /* The target shape is the shape of the result type */
  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
      visitOperands(app, 1);
  if (::mlir::failed(ops))
    return ::mlir::failure();
  auto resultType =
      ::llvm::dyn_cast<::mlir::RankedTensorType>(fromHirType(app.getType()));
  if (!resultType)
    return ::mlir::emitError(loc(app)) << "reshape must produce a tensor";
  return funcyd::funcyReshapeOp::create(
             builder, loc(app), resultType, (*ops)[0],
             builder.getDenseI64ArrayAttr(resultType.getShape()))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::hirBlt_Slice(const hir::AppExpr &app) {
  /* slice t o0 .. on-1 : one offset per dimension, sizes from the result */
  if (app.getArgs().empty())
    return ::mlir::emitError(loc(app)) << "slice expects a tensor operand";
  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
      visitAll(app.getArgs());
  if (::mlir::failed(ops))
    return ::mlir::failure();
  return funcyd::funcySliceOp::create(builder, loc(app),
                                      fromHirType(app.getType()), ops->front(),
                                      ::mlir::ValueRange(*ops).drop_front())
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::hirBlt_Map(const hir::AppExpr &app) {
  /* map f t : f is visited as a function value, ie. a closure */
  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
      visitOperands(app, 2);
  if (::mlir::failed(ops))
    return ::mlir::failure();
  return funcyd::funcyMapOp::create(builder, loc(app),
                                    fromHirType(app.getType()), (*ops)[0],
                                    (*ops)[1])
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::hirBlt_Fold(const hir::AppExpr &app) {
  /* fold f z t */
  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
      visitOperands(app, 3);
  if (::mlir::failed(ops))
    return ::mlir::failure();
  return funcyd::funcyFoldOp::create(builder, loc(app),
                                     fromHirType(app.getType()), (*ops)[0],
                                     (*ops)[1], (*ops)[2])
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::hirBlt_ZipWith(const hir::AppExpr &app) {
  ::llvm::FailureOr<::llvm::SmallVector<::mlir::Value>> ops =
      visitAll(app.getArgs());
  if (::mlir::failed(ops))
    return ::mlir::failure();

  return funcyd::funcyZipWithOp::create(builder, loc(app),
                                        fromHirType(app.getType()), (*ops)[0],
                                        (::mlir::ValueRange{*ops}).drop_front())
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::LetExpr &letExpr) {
  /*
    Strict for now: the bind is evaluated in place. The usage is kept as
    an attribute on the defining op, so a later laziness pass can turn
    lazy bindings into thunks.
  */
  const hir::Binding &binding = letExpr.getBinding();

  ::llvm::FailureOr<::mlir::Value> bound = visit(*letExpr.getBindExpr());
  if (::mlir::failed(bound))
    return ::mlir::failure();

  if (::mlir::Operation *def = bound->getDefiningOp())
    def->setAttr(kUsageAttrName, usageAttr(binding.usage));

  locsByLocId[binding.loc] = *bound;
  return visit(*letExpr.getBody());
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::IfExpr &ifExpr) {
  ::llvm::FailureOr<::mlir::Value> cond = visit(*ifExpr.getCond());
  if (::mlir::failed(cond))
    return ::mlir::failure();

  ::mlir::Type resultType = fromHirType(ifExpr.getType());
  auto ifOp = ::mlir::scf::IfOp::create(builder, loc(ifExpr),
                                        ::mlir::TypeRange{resultType}, *cond,
                                        /*addThenBlock=*/true,
                                        /*addElseBlock=*/true);

  /* Branches are tail positions, each yields the value of the whole if */
  auto importBranch = [&](::mlir::Block &block,
                          const hir::Expr &branch) -> ::mlir::LogicalResult {
    ::mlir::OpBuilder::InsertionGuard guard(builder);
    builder.setInsertionPointToStart(&block);

    ::llvm::FailureOr<::mlir::Value> v = visitExpecting(branch, resultType);
    if (::mlir::failed(v))
      return ::mlir::failure();

    ::mlir::scf::YieldOp::create(builder, loc(branch), ::mlir::ValueRange{*v});
    return ::mlir::success();
  };

  if (::mlir::failed(
          importBranch(ifOp.getThenRegion().front(), *ifExpr.getThen())) ||
      ::mlir::failed(
          importBranch(ifOp.getElseRegion().front(), *ifExpr.getElse())))
    return ::mlir::failure();

  return ifOp.getResult(0);
}

/*
 Similar to if expr however we match by tag. This creates variadic number of
 regions
*/
::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::MatchExpr &matchExpr) {
  ::llvm::FailureOr<::mlir::Value> scrutinee = visit(*matchExpr.getScrutinee());
  if (::mlir::failed(scrutinee))
    return ::mlir::failure();

  const std::vector<hir::MatchExpr::Alt> &alts = matchExpr.getAlts();
  ::llvm::SmallVector<int64_t> tags =
      ::llvm::map_to_vector(alts, [](const hir::MatchExpr::Alt &alt) {
        return static_cast<int64_t>(alt._tag);
      });

  ::mlir::Type resultType = fromHirType(matchExpr.getType());
  auto matchOp = funcyd::funcyMatchOp::create(
      builder, loc(matchExpr), resultType, *scrutinee, tags, alts.size());

  /* One region per alternative, block arguments are the unpacked fields */
  for (auto [alt, region] : ::llvm::zip_equal(alts, matchOp.getAlts())) {
    ::llvm::SmallVector<::mlir::Type> fieldTypes =
        ::llvm::map_to_vector(alt._bindings, [this](const hir::Binding &b) {
          return fromHirType(*b.type);
        });
    ::llvm::SmallVector<::mlir::Location> fieldLocs(fieldTypes.size(),
                                                    loc(matchExpr));

    ::mlir::OpBuilder::InsertionGuard guard(builder);
    ::mlir::Block *block =
        builder.createBlock(&region, {}, fieldTypes, fieldLocs);

    for (auto [binding, value] :
         ::llvm::zip_equal(alt._bindings, block->getArguments()))
      locsByLocId[binding.loc] = value;

    ::llvm::FailureOr<::mlir::Value> v = visitExpecting(*alt._body, resultType);
    if (::mlir::failed(v))
      return ::mlir::failure();

    funcyd::funcyYieldOp::create(builder, loc(*alt._body), *v);
  }

  return matchOp.getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::PackExpr &packExpr) {
  /* A constructor not used as a callee must be nullary */
  if (packExpr.getArity() != 0)
    return ::mlir::emitError(loc(packExpr))
           << "constructor with tag " << packExpr.getTag()
           << " must be applied to " << packExpr.getArity() << " fields";

  return funcyd::funcyPackOp::create(builder, loc(packExpr),
                                     funcyd::PackType::get(&ctx),
                                     packExpr.getTag(), ::mlir::ValueRange{})
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::I32Expr &i32Expr) {
  return ::mlir::arith::ConstantOp::create(
             builder, loc(i32Expr),
             builder.getIntegerAttr(builder.getI32Type(), i32Expr.getVal()))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::I64Expr &i64Expr) {
  return ::mlir::arith::ConstantOp::create(
             builder, loc(i64Expr),
             builder.getIntegerAttr(builder.getI64Type(), i64Expr.getVal()))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::F32Expr &f32Expr) {
  return ::mlir::arith::ConstantOp::create(
             builder, loc(f32Expr),
             builder.getFloatAttr(builder.getF32Type(), f32Expr.getVal()))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::F64Expr &f64Expr) {
  return ::mlir::arith::ConstantOp::create(
             builder, loc(f64Expr),
             builder.getFloatAttr(builder.getF64Type(), f64Expr.getVal()))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::CharExpr &charExpr) {
  return ::mlir::arith::ConstantOp::create(
             builder, loc(charExpr),
             builder.getIntegerAttr(builder.getI8Type(),
                                    ::llvm::APInt(8, static_cast<unsigned char>(
                                                         charExpr.getVal()))))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::TensorExpr &tensorExpr) {
  /* Whole tensor becomes a single constant (dense attribute) */
  auto type =
      ::llvm::cast<::mlir::RankedTensorType>(fromHirType(tensorExpr.getType()));
  ::mlir::Type elementType = type.getElementType();

  ::llvm::SmallVector<::mlir::Attribute> elements;
  if (const auto *floats =
          ::std::get_if<hir::TensorExpr::Floats>(&tensorExpr.getVals())) {
    for (double val : *floats)
      elements.push_back(builder.getFloatAttr(elementType, val));
  } else {
    const unsigned width = elementType.getIntOrFloatBitWidth();
    /* Parser has checked the range. Truncation only drops the sign bits */
    for (::std::int64_t val :
         ::std::get<hir::TensorExpr::Ints>(tensorExpr.getVals()))
      elements.push_back(builder.getIntegerAttr(
          elementType, ::llvm::APInt(64, val, /*isSigned=*/true).trunc(width)));
  }

  return ::mlir::arith::ConstantOp::create(
             builder, loc(tensorExpr),
             ::mlir::DenseElementsAttr::get(type, elements))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::TrueExpr &trueExpr) {
  return ::mlir::arith::ConstantOp::create(
             builder, loc(trueExpr),
             builder.getIntegerAttr(builder.getI1Type(), ::llvm::APInt(1, 1)))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::FalseExpr &falseExpr) {
  return ::mlir::arith::ConstantOp::create(
             builder, loc(falseExpr),
             builder.getIntegerAttr(builder.getI1Type(), ::llvm::APInt(1, 0)))
      .getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::UnitExpr &unitExpr) {
  return funcyd::funcyUnitOp::create(builder, loc(unitExpr)).getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::WorldExpr &worldExpr) {
  return funcyd::funcyWorldOp::create(builder, loc(worldExpr)).getResult();
}

::llvm::FailureOr<::mlir::Value>
HirImporter::visit_impl(const hir::ErrorExpr &errorExpr) {
  /* Untyped error takes the type its context expects */
  ::mlir::Type type = fromHirType(errorExpr.getType());
  if (::llvm::isa<funcyd::AnyType>(type) && expectedType)
    type = expectedType;

  return funcyd::funcyErrorOp::create(builder, loc(errorExpr), type)
      .getResult();
}

} // namespace

::mlir::OwningOpRef<::mlir::ModuleOp> importHir(const hir::Program &program,
                                                ::mlir::MLIRContext &ctx,
                                                ::llvm::StringRef name) {
  ctx.loadDialect<funcyd::funcyDialect, ::mlir::func::FuncDialect,
                  ::mlir::arith::ArithDialect, ::mlir::scf::SCFDialect>();
  return HirImporter(ctx, name).run(program);
}

} // namespace funcy
