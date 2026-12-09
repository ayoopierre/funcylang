#include <funcy/conversions/runtime/runtimeAbi.h>

#include <mlir/IR/BuiltinOps.h>

namespace funcy {

::mlir::Value emitSizeOf(::mlir::OpBuilder &builder, ::mlir::Location loc,
                         ::mlir::Type type) {
  ::mlir::LLVM::LLVMPointerType ptrType =
      ::mlir::LLVM::LLVMPointerType::get(builder.getContext());
  ::mlir::Value null = ::mlir::LLVM::ZeroOp::create(builder, loc, ptrType);
  ::mlir::Value end =
      ::mlir::LLVM::GEPOp::create(builder, loc, ptrType, type, null,
                                  ::llvm::ArrayRef<::mlir::LLVM::GEPArg>{1});
  return ::mlir::LLVM::PtrToIntOp::create(builder, loc, builder.getI64Type(),
                                          end);
}

::mlir::Value emitFieldPtr(::mlir::OpBuilder &builder, ::mlir::Location loc,
                           ::mlir::LLVM::LLVMStructType type,
                           ::mlir::Value base, unsigned index) {
  ::mlir::LLVM::LLVMPointerType pointerType =
      ::mlir::LLVM::LLVMPointerType::get(builder.getContext());
  return ::mlir::LLVM::GEPOp::create(
      builder, loc, pointerType, type, base,
      ::llvm::ArrayRef<::mlir::LLVM::GEPArg>{0, static_cast<int32_t>(index)});
}

/* {i64 tag, fields...} */
::mlir::LLVM::LLVMStructType boxType(::mlir::MLIRContext *ctx,
                                     ::mlir::TypeRange fields) {
  ::llvm::SmallVector<::mlir::Type> body{::mlir::IntegerType::get(ctx, 64)};
  ::llvm::append_range(body, fields);
  return ::mlir::LLVM::LLVMStructType::getLiteral(ctx, body);
}

::mlir::LLVM::LLVMStructType envType(::mlir::MLIRContext *ctx,
                                     ::mlir::TypeRange captures) {
  ::llvm::SmallVector<::mlir::Type> fields{
      ::mlir::LLVM::LLVMPointerType::get(ctx)};
  ::llvm::append_range(fields, captures);
  return ::mlir::LLVM::LLVMStructType::getLiteral(ctx, fields);
}

::mlir::Value emitLoadField(::mlir::OpBuilder &builder, ::mlir::Location loc,
                            ::mlir::LLVM::LLVMStructType type,
                            ::mlir::Value base, unsigned index) {
  ::mlir::Value fieldPtr = emitFieldPtr(builder, loc, type, base, index);
  return ::mlir::LLVM::LoadOp::create(builder, loc, type.getBody()[index],
                                      fieldPtr);
}

void emitStoreField(::mlir::OpBuilder &builder, ::mlir::Location loc,
                    ::mlir::LLVM::LLVMStructType type, ::mlir::Value base,
                    unsigned index, ::mlir::Value value) {
  ::mlir::Value fieldPtr = emitFieldPtr(builder, loc, type, base, index);
  ::mlir::LLVM::StoreOp::create(builder, loc, value, fieldPtr);
}

/* funcy_rt_alloc(sizeof type). The declaration is created by prepare. */
::mlir::Value emitAlloc(::mlir::OpBuilder &builder, ::mlir::Location loc,
                        const RuntimeAbi &abi, ::mlir::Type type) {
  ::mlir::Value size = emitSizeOf(builder, loc, type);
  return abi.call(builder, loc, RuntimeFn::Alloc, size).getResult();
}

::mlir::Value castIfNeeded(::mlir::OpBuilder &builder, ::mlir::Location loc,
                           ::mlir::Value value, ::mlir::Type to) {
  if (value.getType() == to)
    return value;
  return ::mlir::UnrealizedConversionCastOp::create(builder, loc, to, value)
      .getResult(0);
}

std::string trampolineName(::llvm::StringRef callee, size_t captures) {
  return (callee + "$clo" + ::llvm::Twine(captures)).str();
}

::std::string formatRuntimeMessage(::mlir::Location loc,
                                   ::llvm::StringRef waht) {
  std::string out;
  ::llvm::raw_string_ostream os(out);
  if (auto fileLoc = loc->findInstanceOf<::mlir::FileLineColLoc>()) {
    os << fileLoc.getFilename().getValue() << ":" << fileLoc.getLine() << ":"
       << fileLoc.getColumn() << ": ";
  }
  os << waht;
  return out;
}
} // namespace funcy