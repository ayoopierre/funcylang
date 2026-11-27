#include <funcy/dialects/funcy/funcyOps.h>
#include <funcy/dialects/funcy/funcyTypes.h>

#include <mlir/IR/Builders.h>
#include <mlir/IR/OpImplementation.h>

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
 NOTE: Actually custom builders may be a bad idea. The walker itself may
 capture this logic.
*/

void funcyConstI64Op::build(::mlir::OpBuilder &builder,
                            ::mlir::OperationState &opState, int64_t value) {
  build(builder, opState, builder.getI64Type(),
        builder.getI64IntegerAttr(value));
}

void funcyConstI32Op::build(::mlir::OpBuilder &builder,
                            ::mlir::OperationState &opState, int32_t value) {
  build(builder, opState, builder.getI32Type(),
        builder.getI32IntegerAttr(value));
}

void funcyConstI8Op::build(::mlir::OpBuilder &builder,
                           ::mlir::OperationState &opState, int8_t value) {
  build(builder, opState, builder.getI8Type(), builder.getI8IntegerAttr(value));
}

void funcyConstF64Op::build(::mlir::OpBuilder &builder,
                            ::mlir::OperationState &opState, double value) {
  build(builder, opState, builder.getF64Type(), builder.getF64FloatAttr(value));
}

void funcyConstF32Op::build(::mlir::OpBuilder &builder,
                            ::mlir::OperationState &opState, float value) {
  build(builder, opState, builder.getF32Type(), builder.getF32FloatAttr(value));
}

void funcyConstBoolOp::build(::mlir::OpBuilder &builder,
                             ::mlir::OperationState &opState, bool value) {
  build(builder, opState, builder.getI1Type(), builder.getBoolAttr(value));
}

void funcyTransposeOp::build(::mlir::OpBuilder &builder,
                             ::mlir::OperationState &opState,
                             ::mlir::Value arg) {
  ::mlir::Type argType = arg.getType(), retType;
  if (auto rt = ::llvm::dyn_cast<::mlir::RankedTensorType>(argType);
      rt && rt.getRank() == 2) {
    retType = mlir::RankedTensorType::get({rt.getDimSize(1), rt.getDimSize(0)},
                                          rt.getElementType());
  }
  build(builder, opState, retType, arg);
}

void funcyPermuteOp::build(::mlir::OpBuilder &builder,
                           ::mlir::OperationState &opState, ::mlir::Value arg,
                           ::llvm::ArrayRef<int64_t> permutation) {
  ::mlir::Type argType = arg.getType(), retType;

  if (auto rt = ::llvm::dyn_cast<::mlir::RankedTensorType>(argType); rt) {
    ::llvm::ArrayRef<int64_t> argShape = rt.getShape();
    ::llvm::SmallVector<int64_t> newShape;
    newShape.reserve(permutation.size());

    for (int64_t idx : permutation)
      newShape.push_back(argShape[idx]);

    retType = ::mlir::RankedTensorType::get(newShape, rt.getElementType());
  }

  build(builder, opState, retType, arg);
}

void funcyCastOp::build(::mlir::OpBuilder &builder,
                        ::mlir::OperationState &opState, ::mlir::Value arg,
                        ::mlir::Type targetType) {
  /* Operand and target type info should be sufficient to lower later */
  build(builder, opState, targetType, arg);
}

void funcyClosureCreateOp::build(::mlir::OpBuilder &builder,
                                 ::mlir::OperationState &opState,
                                 ::mlir::func::FuncOp func,
                                 ::llvm::ArrayRef<::mlir::Value> captures) {
  opState.addOperands(captures);
  opState.addAttribute("callable",
                       ::mlir::FlatSymbolRefAttr::get(func.getOperation()));
  opState.addTypes(
      {ClosureType::get(builder.getContext(), func.getFunctionType())});
}
} // namespace funcy::funcyd