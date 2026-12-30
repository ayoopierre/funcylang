#pragma once
#include <mlir/Dialect/LLVMIR/LLVMDialect.h>
#include <mlir/Dialect/LLVMIR/LLVMTypes.h>
#include <mlir/IR/Builders.h>

namespace funcy {

enum class RuntimeFn : unsigned { Alloc, Error, PutChar, AllocTensor, Count };

struct RuntimeFnInfo {
  ::llvm::StringLiteral name;
  bool noReturn;
  bool noAliasResult; /* Result beeing a fresh allocation */
};

class RuntimeAbi {
public:
  explicit RuntimeAbi(::mlir::MLIRContext *ctx);

  static const RuntimeFnInfo &info(RuntimeFn fn);
  ::mlir::LLVM::LLVMFunctionType type(RuntimeFn fn) const;
  ::mlir::FlatSymbolRefAttr symbol(RuntimeFn fn) const;

  ::mlir::LLVM::CallOp call(::mlir::OpBuilder &b, ::mlir::Location loc,
                            RuntimeFn fn, ::mlir::ValueRange args) const;

  void emitError(::mlir::OpBuilder &b, ::mlir::Location loc,
                 ::mlir::FlatSymbolRefAttr msg) const;

  ::mlir::Type ptrTy, i8Ty, i64Ty, voidTy;

private:
  ::mlir::MLIRContext *ctx;
};

} // namespace funcy