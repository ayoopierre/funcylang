#include <funcy/conversions/runtime/runtimeAbi.h>

namespace funcy {

namespace {
constexpr RuntimeFnInfo kRtFns[] = {
    /* Alloc   */ {"funcy_rt_alloc", /*noReturn=*/false,
                   /*noAliasResult=*/true},
    /* Error   */ {"funcy_rt_error", true, false},
    /* PutChar */ {"funcy_rt_putchar", false, false},
    /* AllocTensor */ {"funcyrt_alloc_tensor", false, true},
};
static_assert(std::size(kRtFns) == static_cast<unsigned>(RuntimeFn::Count));
} // namespace

RuntimeAbi::RuntimeAbi(::mlir::MLIRContext *ctx)
    : ptrTy(::mlir::LLVM::LLVMPointerType::get(ctx)),
      i8Ty(::mlir::IntegerType::get(ctx, 8)),
      i64Ty(::mlir::IntegerType::get(ctx, 64)),
      voidTy(::mlir::LLVM::LLVMVoidType::get(ctx)), ctx(ctx) {}

const RuntimeFnInfo &RuntimeAbi::info(RuntimeFn fn) {
  return kRtFns[static_cast<unsigned>(fn)];
}

::mlir::LLVM::LLVMFunctionType RuntimeAbi::type(RuntimeFn fn) const {
  switch (fn) {
  case RuntimeFn::Alloc:
    return ::mlir::LLVM::LLVMFunctionType::get(ptrTy, {i64Ty});
  case RuntimeFn::Error:
    return ::mlir::LLVM::LLVMFunctionType::get(voidTy, {ptrTy});
  case RuntimeFn::PutChar:
    return ::mlir::LLVM::LLVMFunctionType::get(voidTy, {i8Ty});
  case RuntimeFn::AllocTensor:
    return ::mlir::LLVM::LLVMFunctionType::get(voidTy, {i64Ty});
  case RuntimeFn::Count:
    break;
  }
  llvm_unreachable("bad RuntimeFn");
}

::mlir::FlatSymbolRefAttr RuntimeAbi::symbol(RuntimeFn fn) const {
  return ::mlir::FlatSymbolRefAttr::get(ctx, info(fn).name);
}

::mlir::LLVM::CallOp RuntimeAbi::call(::mlir::OpBuilder &b,
                                      ::mlir::Location loc, RuntimeFn fn,
                                      ::mlir::ValueRange args) const {
  return ::mlir::LLVM::CallOp::create(b, loc, type(fn), symbol(fn),
                                      args); // (checked) builder
}

void RuntimeAbi::emitError(::mlir::OpBuilder &b, ::mlir::Location loc,
                           ::mlir::FlatSymbolRefAttr msg) const {
  ::mlir::Value str = ::mlir::LLVM::AddressOfOp::create(b, loc, ptrTy, msg);
  call(b, loc, RuntimeFn::Error, str);
}

} // namespace funcy