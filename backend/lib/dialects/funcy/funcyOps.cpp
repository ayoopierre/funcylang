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
    return emitOpError("'")
           << getCallable() << "' does not reference a valid function";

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
    return emitOpError("argument types do not match closure signature ") << sig;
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
/* Builtin ops */

::mlir::LogicalResult funcyMulOp::verify() {
  if (::llvm::isa<::mlir::ShapedType>(getResult().getType()))
    return emitOpError("is scalar only; use funcy.hadamard_prod or "
                       "funcy.matmul for tensors");
  return ::mlir::success();
}

::mlir::LogicalResult funcyReshapeOp::verify() {
  auto src = ::llvm::dyn_cast<::mlir::RankedTensorType>(getArg().getType());
  auto dst = ::llvm::dyn_cast<::mlir::RankedTensorType>(getResult().getType());
  if (!src || !dst)
    return emitOpError("expects ranked tensor operand and result");
  if (src.getElementType() != dst.getElementType())
    return emitOpError("element type must be preserved");
  if (!src.hasStaticShape() || !dst.hasStaticShape())
    return emitOpError("expects static shapes");
  if (src.getNumElements() != dst.getNumElements())
    return emitOpError("element count mismatch: ")
           << src.getNumElements() << " vs " << dst.getNumElements();
  if (getShape() != dst.getShape())
    return emitOpError("shape attribute does not match the result type");
  return ::mlir::success();
}

::mlir::LogicalResult funcyMatMulOp::verify() {
  auto lhs = ::llvm::dyn_cast<::mlir::RankedTensorType>(getLhs().getType());
  auto rhs = ::llvm::dyn_cast<::mlir::RankedTensorType>(getRhs().getType());
  auto res = ::llvm::dyn_cast<::mlir::RankedTensorType>(getResult().getType());
  if (!lhs || !rhs || !res)
    return emitOpError("expects ranked tensor operands and result");
  if (lhs.getRank() == 0 || rhs.getRank() == 0)
    return emitOpError("operands must have rank >= 1");
  if (lhs.getElementType() != rhs.getElementType() ||
      lhs.getElementType() != res.getElementType())
    return emitOpError("element types must match");
  if (lhs.getShape().back() != rhs.getShape().front())
    return emitOpError("contracted dimensions differ: ")
           << lhs.getShape().back() << " vs " << rhs.getShape().front();

  ::llvm::SmallVector<int64_t> expected(lhs.getShape().drop_back());
  ::llvm::append_range(expected, rhs.getShape().drop_front());
  if (::llvm::ArrayRef<int64_t>(expected) != res.getShape())
    return emitOpError("result shape does not match the contraction of ")
           << lhs << " and " << rhs;
  return ::mlir::success();
}

::mlir::LogicalResult funcySliceOp::verify() {
  auto src = ::llvm::cast<::mlir::RankedTensorType>(getSource().getType());
  auto res = ::llvm::cast<::mlir::RankedTensorType>(getResult().getType());
  if (static_cast<int64_t>(getOffsets().size()) != src.getRank())
    return emitOpError("expects one offset per dimension (")
           << src.getRank() << "), got " << getOffsets().size();
  if (res.getRank() != src.getRank())
    return emitOpError("result rank must equal source rank");
  if (res.getElementType() != src.getElementType())
    return emitOpError("element type must be preserved");
  for (auto [s, r] : ::llvm::zip_equal(src.getShape(), res.getShape()))
    if (!::mlir::ShapedType::isDynamic(s) && r > s)
      return emitOpError("slice size ") << r << " exceeds dimension " << s;
  return ::mlir::success();
}

::mlir::LogicalResult funcyMapOp::verify() {
  ::mlir::FunctionType sig = getFn().getType().getSignature();
  auto src = ::llvm::cast<::mlir::RankedTensorType>(getSource().getType());
  auto res = ::llvm::cast<::mlir::RankedTensorType>(getResult().getType());
  if (sig.getNumInputs() != 1 || sig.getNumResults() != 1)
    return emitOpError("function must take one argument, got ") << sig;
  if (sig.getInput(0) != src.getElementType())
    return emitOpError("function argument ")
           << sig.getInput(0) << " does not match element type "
           << src.getElementType();
  if (sig.getResult(0) != res.getElementType())
    return emitOpError("function result ")
           << sig.getResult(0) << " does not match result element type "
           << res.getElementType();
  if (src.getShape() != res.getShape())
    return emitOpError("result shape must equal source shape");
  return ::mlir::success();
}

::mlir::LogicalResult funcyZipWithOp::verify() {
  ::mlir::FunctionType sig = getFn().getType().getSignature();
  auto resultType = ::llvm::cast<::mlir::RankedTensorType>(getType());
  auto tensorTypes = ::llvm::map_range(
      getTensors().getTypes(), [](::mlir::Type tensorType) {
        return ::llvm::cast<::mlir::RankedTensorType>(tensorType);
      });

  if (getTensors().empty())
    return emitOpError("expects at least one tensor");

  /* Check if number of operands for fn and tensor number match */
  if (sig.getNumInputs() != getTensors().size())
    return emitOpError("fn passed to zip with has wrong arity (")
           << sig.getNumInputs() << ") while there are " << getTensors().size()
           << " tensors";

  /* Check if fn returns single value */
  if (sig.getNumResults() != 1)
    return emitOpError(
        "fn passed to zip with should return single scalar value");

  /* Ensure that fn returns scalar */
  if (!::llvm::isa<::mlir::IntegerType, ::mlir::FloatType>(sig.getResult(0)))
    return emitOpError(
               "fn for zip with should return a scalar type but returns ")
           << sig.getResult(0);

  /* Check if operand types match tensor types. Zip yields one tuple per step,
   * the lambda has to unpack it. */
  if (!::llvm::all_of(
          ::llvm::zip_equal(
              sig.getInputs(),
              ::llvm::map_range(tensorTypes,
                                [](::mlir::RankedTensorType tensorType) {
                                  return tensorType.getElementType();
                                })),
          [](const auto &types) {
            auto [argTy, elemTy] = types;
            return argTy == elemTy;
          }))
    return emitOpError(
        "mismatch between fn argument types and tensor element types");

  /* Check all tensors (and the result) of same shape */
  if (!::llvm::all_of(
          ::llvm::map_range(tensorTypes,
                            [](::mlir::RankedTensorType tensorType) {
                              return tensorType.getShape();
                            }),
          [&](::llvm::ArrayRef<int64_t> shape) {
            return shape == resultType.getShape();
          }))
    return emitOpError("shape mismatch between tensors in zip with");

  /* Check if result holds what fn returns */
  if (resultType.getElementType() != sig.getResult(0))
    return emitOpError("result element type must be the return type of fn");
  return ::mlir::success();
}

::mlir::LogicalResult funcyFoldOp::verify() {
  ::mlir::FunctionType sig = getFn().getType().getSignature();
  auto src = ::llvm::cast<::mlir::RankedTensorType>(getSource().getType());
  ::mlir::Type elem = src.getElementType();
  auto expected = ::mlir::FunctionType::get(getContext(), {elem, elem}, elem);
  if (sig != expected)
    return emitOpError("function must have type ")
           << expected << ", got " << sig;
  if (getInit().getType() != elem || getResult().getType() != elem)
    return emitOpError("init and result must have the element type ") << elem;
  return ::mlir::success();
}

::mlir::OpFoldResult
funcyTensorViewOp::fold(funcyTensorViewOp::FoldAdaptor adaptor) {
  (void)adaptor;
  ::mlir::Value arg = getOperand();

  if (auto parentOp = arg.getDefiningOp<funcyTensorPublishOp>()) {
    if (parentOp->getNumOperands() != 1)
      return {};
    return parentOp->getOperands()[0];
  }

  return {};
};

::mlir::OpFoldResult
funcyTensorPublishOp::fold(funcyTensorPublishOp::FoldAdaptor adaptor) {
  (void)adaptor;
  ::mlir::Value arg = getOperand();

  if (auto parentOp = arg.getDefiningOp<funcyTensorViewOp>()) {
    if (parentOp->getNumOperands() != 1)
      return {};
    return parentOp->getOperands()[0];
  }

  return {};
}

::mlir::LogicalResult funcyFillOp::verify() {
  ::mlir::Value arg = getArg();

  if (!::llvm::isa<::mlir::IntegerType, ::mlir::FloatType>(arg.getType())) {
    return emitOpError("fill op argument must be scalar not ") << arg.getType();
  }
  return ::mlir::success();
}
} // namespace funcy::funcyd
