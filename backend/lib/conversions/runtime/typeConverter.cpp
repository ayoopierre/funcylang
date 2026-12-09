#include <funcy/conversions/runtime/typeConverter.h>

namespace funcy {

FuncyToRuntimeTypeConverter::FuncyToRuntimeTypeConverter(
    ::mlir::MLIRContext &ctx)
    : ctx(ctx) {
  /* On unknowne type basically noop */
  addConversion([](::mlir::Type t) { return t; });
  addConversion([&](funcyd::PackType) {
    return ::mlir::LLVM::LLVMPointerType::get(&this->ctx);
  });
  addConversion([&](funcyd::ClosureType) {
    return ::mlir::LLVM::LLVMPointerType::get(&this->ctx);
  });
  addConversion([&](funcyd::WorldType) {
    return ::mlir::IntegerType::get(&this->ctx, 8);
  });
  addConversion([&](funcyd::WorldType) {
    return ::mlir::IntegerType::get(&this->ctx, 8);
  });

  /* Those type should never reach this point */
  addConversion([](funcyd::AnyType) { return ::mlir::Type(); });
  addConversion([](funcyd::ErrorType) { return ::mlir::Type(); });

  auto cast = [](::mlir::OpBuilder &builder, ::mlir::Type to,
                 ::mlir::ValueRange args,
                 ::mlir::Location loc) -> ::mlir::Value {
    return ::mlir::UnrealizedConversionCastOp::create(builder, loc, to, args)
        ->getResult(0);
  };

  addSourceMaterialization(cast);
  addTargetMaterialization(cast);
};
} // namespace funcy