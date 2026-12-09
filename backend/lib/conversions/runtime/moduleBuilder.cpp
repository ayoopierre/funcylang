#include <funcy/conversions/runtime/moduleBuilder.h>

namespace funcy {

ModuleBuilder::ModuleBuilder(::mlir::ModuleOp module, const RuntimeAbi &abi)
    : module(module), abi(abi), rewriter(module->getContext()),
      symbols(module) {}

::mlir::LogicalResult ModuleBuilder::claimName(::mlir::Location loc,
                                               ::llvm::StringRef name) {
  if (::mlir::Operation *clash = symbols.lookup(name))
    return ::mlir::emitError(loc)
           << "funcy-runtime-preapre: symvol '" << name
           << "' is reserver by runtime lowering but already declared here: "
           << clash->getLoc();
  return ::mlir::success();
}

void ModuleBuilder::setInsertionPointFor(Section s) {
  for (int i = static_cast<int>(s); i >= 0; --i)
    if (::mlir::Operation *end = sectionEnd[i]) {
      rewriter.setInsertionPointAfter(end);
      return;
    }
  rewriter.setInsertionPointToStart(module.getBody());
}


void ModuleBuilder::registerInSection(Section section, ::mlir::Operation *op) {
  sectionEnd[static_cast<unsigned int>(section)] = op;
  symbols.insert(op);
}

::mlir::LogicalResult ModuleBuilder::declareRuntimeFunctions() {
  for (unsigned i{0}; i < static_cast<unsigned>(RuntimeFn::Count); ++i) {
    RuntimeFn fn = static_cast<RuntimeFn>(i);
    const RuntimeFnInfo &info = RuntimeAbi::info(fn);

    if (::mlir::failed(claimName(module->getLoc(), info.name)))
      return ::mlir::failure();

    setInsertionPointFor(Section::RuntimeDecls);
    auto declaration = ::mlir::LLVM::LLVMFuncOp::create(
        rewriter, module->getLoc(), info.name, abi.type(fn));

    declaration.setNoUnwind(true);
    if (info.noReturn)
      declaration.setNoreturn(true);
    if (info.noAliasResult)
      declaration.setResultAttr(0,
                                ::mlir::LLVM::LLVMDialect::getNoAliasAttrName(),
                                rewriter.getUnitAttr());

    registerInSection(Section::RuntimeDecls, declaration);
  }

  return ::mlir::success();
}

::mlir::FlatSymbolRefAttr ModuleBuilder::internString(::llvm::StringRef text) {
  if (auto it = strings.find(text); it != strings.end())
    return it->second;

  /* Find first avaible name for symbol */
  std::string name;
  do
    name = ("funcy.str." + ::llvm::Twine(nextString++)).str();
  while (symbols.lookup(name));

  ::mlir::OpBuilder::InsertionGuard guard(rewriter);
  setInsertionPointFor(Section::Strings);

  std::string data = (text + ::llvm::StringRef("\0", 1)).str();
  ::mlir::LLVM::LLVMArrayType arrayType =
      ::mlir::LLVM::LLVMArrayType::get(abi.i8Ty, data.size());

  ::mlir::LLVM::GlobalOp global = ::mlir::LLVM::GlobalOp::create(
      rewriter, module->getLoc(), arrayType, true,
      ::mlir::LLVM::linkage::Linkage::Private, name,
      rewriter.getStringAttr(data));

  registerInSection(Section::Strings, global);
  ::mlir::FlatSymbolRefAttr symbol =
      ::mlir::FlatSymbolRefAttr::get(global.getSymNameAttr());

  strings[text] = symbol;

  return symbol;
}

::mlir::FailureOr<::mlir::LLVM::GlobalOp>
ModuleBuilder::createZeroGlobal(::mlir::Location loc, ::llvm::StringRef name,
                                ::mlir::Type type) {
  if (::mlir::failed(claimName(loc, name)))
    return ::mlir::failure();

  ::mlir::OpBuilder::InsertionGuard guard(rewriter);
  setInsertionPointFor(Section::Globals);
  ::mlir::LLVM::GlobalOp global = ::mlir::LLVM::GlobalOp::create(
      rewriter, loc, type, false, ::mlir::LLVM::linkage::Linkage::Internal,
      name, ::mlir::Attribute());

  rewriter.createBlock(&global.getInitializerRegion());
  ::mlir::Value zero = ::mlir::LLVM::ZeroOp::create(rewriter, loc, type);
  ::mlir::LLVM::ReturnOp::create(rewriter, loc, zero);
  registerInSection(Section::Globals, global);
  return global;
}

::mlir::FailureOr<::mlir::func::FuncOp>
ModuleBuilder::createFunc(::mlir::Location loc, ::llvm::StringRef name,
                          ::mlir::FunctionType type,
                          ::mlir::Operation *anchor) {
  if (::mlir::failed(claimName(loc, name)))
    return ::mlir::failure();

  ::mlir::OpBuilder::InsertionGuard guard(rewriter);
  if (anchor)
    rewriter.setInsertionPoint(anchor);
  else
    rewriter.setInsertionPointToEnd(module.getBody());

  ::mlir::func::FuncOp func =
      ::mlir::func::FuncOp::create(rewriter, loc, name, type);
  symbols.insert(func);
  return func;
}

void ModuleBuilder::eraseSymbol(::mlir::Operation *symbolOp) {
  symbols.remove(symbolOp);
  rewriter.eraseOp(symbolOp);
}

} // namespace funcy