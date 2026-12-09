#include <funcy/conversions/runtime/runtimeAbi.h>

#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/LLVMIR/LLVMDialect.h>
#include <mlir/IR/PatternMatch.h>
#include <mlir/IR/SymbolTable.h>

namespace funcy {
::mlir::LLVM::LLVMStructType boxType(::mlir::MLIRContext *ctx,
                                     ::mlir::TypeRange fields);

::mlir::LLVM::LLVMStructType envType(::mlir::MLIRContext *ctx,
                                     ::mlir::TypeRange captures);

::mlir::Value emitSizeOf(::mlir::OpBuilder &b, ::mlir::Location loc,
                         ::mlir::Type ty);

::mlir::Value emitFieldPtr(::mlir::OpBuilder &b, ::mlir::Location loc,
                           ::mlir::LLVM::LLVMStructType ty, ::mlir::Value base,
                           unsigned index);

::mlir::Value emitLoadField(::mlir::OpBuilder &b, ::mlir::Location loc,
                            ::mlir::LLVM::LLVMStructType ty, ::mlir::Value base,
                            unsigned index);

void emitStoreField(::mlir::OpBuilder &b, ::mlir::Location loc,
                    ::mlir::LLVM::LLVMStructType ty, ::mlir::Value base,
                    unsigned index, ::mlir::Value value);

::mlir::Value emitAlloc(::mlir::OpBuilder &b, ::mlir::Location loc,
                        const RuntimeAbi &abi, ::mlir::Type ty);

::mlir::Value castIfNeeded(::mlir::OpBuilder &b, ::mlir::Location loc,
                           ::mlir::Value v, ::mlir::Type to);

std::string formatRuntimeMessage(::mlir::Location loc, ::llvm::StringRef what);
} // namespace funcy