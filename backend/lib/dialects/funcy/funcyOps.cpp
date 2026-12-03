#include <funcy/dialects/funcy/funcyOps.h>
#include <funcy/dialects/funcy/funcyTypes.h>

#include <mlir/IR/Builders.h>
#include <mlir/IR/OpImplementation.h>

#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/STLExtras.h>

#define GET_OP_CLASSES
#include <funcy/dialects/funcy/FuncyOps.cpp.inc>

namespace funcy::funcyd {
/*
 NOTE: At point of the op creation we assume everything is correct. For
 instance when creating a transpose op we need a rank-2 tensor, which should
 be provided as argument. Those arguments are (at least in trivial case)
 provided for instance from constant tensor op. Therefore when creating
 a instance of ::mlir::Value, which under the hood is of RankedTensorType
 we can already assert appropriate type, and error there. Notice that those
 are AST walker level builders, and are not directly in MLIR enviroment, this
 means that asserting appropriate types and context is the responsibility of
 the AST walker.
*/

/*
 NOTE: We use here the generic op builder overload, which takes return
 type and operands directly. If needed, and we have such custom builder
 defined in table gen, it may also take range of named attributes. Note
 however that those attributes are applied to the op itself not operands
 or the return type.
*/

/*
 NOTE: Custom builders were removed - the importer always provides the
 result type taken from HIR, so the ODS-generated builders suffice.
*/

/*
 Verifiers. The HIR importer trusts frontend types, these checks guard
 the dialect invariants for any producer (importer, passes, .mlir files).
*/

::mlir::LogicalResult funcyClosureCreateOp::verifySymbolUses(
    ::mlir::SymbolTableCollection &symbolTable) {
  auto callee = symbolTable.lookupNearestSymbolFrom<::mlir::func::FuncOp>(
      *this, getCallableAttr());
  if (!callee)
    return emitOpError("'") << getCallable()
                            << "' does not reference a valid function";

  ::mlir::FunctionType calleeType = callee.getFunctionType();
  ::mlir::FunctionType closureSig = getResult().getType().getSignature();
  const size_t numCaptures = getCaptures().size();

  if (numCaptures + closureSig.getNumInputs() != calleeType.getNumInputs())
    return emitOpError("captures plus closure arguments must match the arity "
                       "of the callee");

  for (auto [idx, capture] : ::llvm::enumerate(getCaptures()))
    if (capture.getType() != calleeType.getInput(idx))
      return emitOpError("capture #") << idx << " type mismatch";

  if (calleeType.getInputs().drop_front(numCaptures) !=
          closureSig.getInputs() ||
      calleeType.getResults() != closureSig.getResults())
    return emitOpError("closure signature ")
           << closureSig << " does not match the remainder of " << calleeType;

  return ::mlir::success();
}

::mlir::LogicalResult funcyClosureAppOp::verify() {
  ::mlir::FunctionType sig = getClosure().getType().getSignature();

  if (::mlir::TypeRange(getArgs()) != ::mlir::TypeRange(sig.getInputs()))
    return emitOpError("argument types do not match closure signature ")
           << sig;
  if (sig.getNumResults() != 1 || sig.getResult(0) != getResult().getType())
    return emitOpError("result type does not match closure signature ") << sig;

  return ::mlir::success();
}

static ::mlir::LogicalResult verifyYieldedType(::mlir::Operation *op,
                                               ::mlir::Region &region,
                                               ::mlir::Type expected) {
  auto yield = ::llvm::dyn_cast<funcyYieldOp>(region.front().getTerminator());
  if (!yield)
    return op->emitOpError("region must end with funcy.yield");
  if (yield.getValue().getType() != expected)
    return op->emitOpError("yields ")
           << yield.getValue().getType() << " but expected " << expected;
  return ::mlir::success();
}

::mlir::LogicalResult funcyMatchOp::verify() {
  if (getTags().size() != getAlts().size())
    return emitOpError("expected one tag per alternative, got ")
           << getTags().size() << " tags and " << getAlts().size()
           << " alternatives";

  ::llvm::SmallDenseSet<int64_t> seen;
  for (int64_t tag : getTags())
    if (!seen.insert(tag).second)
      return emitOpError("duplicate tag ") << tag;

  for (::mlir::Region &alt : getAlts())
    if (::mlir::failed(verifyYieldedType(*this, alt, getResult().getType())))
      return ::mlir::failure();

  return ::mlir::success();
}

::mlir::LogicalResult funcyCafOp::verify() {
  if (getBody().front().getNumArguments() != 0)
    return emitOpError("body must not have arguments");
  return verifyYieldedType(*this, getBody(), getType());
}

::mlir::LogicalResult
funcyCafRefOp::verifySymbolUses(::mlir::SymbolTableCollection &symbolTable) {
  auto caf =
      symbolTable.lookupNearestSymbolFrom<funcyCafOp>(*this, getCafAttr());
  if (!caf)
    return emitOpError("'") << getCaf() << "' does not reference a valid CAF";
  if (caf.getType() != getResult().getType())
    return emitOpError("result type ")
           << getResult().getType() << " does not match CAF type "
           << caf.getType();
  return ::mlir::success();
}
} // namespace funcy::funcyd