#pragma once
#include <funcy/conversions/runtime/runtimeAbi.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/IR/PatternMatch.h>
#include <mlir/IR/SymbolTable.h>

#include <array>

namespace funcy {

enum class Section : unsigned { RuntimeDecls, Strings, Globals, Count };

class ModuleBuilder {
public:
  ModuleBuilder(::mlir::ModuleOp module, const RuntimeAbi &abi);

  ::mlir::ModuleOp getModule() const { return module; }
  ::mlir::IRRewriter &getRewriter() { return rewriter; }
  const RuntimeAbi &getAbi() const { return abi; }

  /* Declares every runtime function (enum order) in the RuntimeDecls section.
     Fails if a user symbol already uses a runtime name. */
  ::mlir::LogicalResult declareRuntimeFunctions();

  /* Returns the symbol of a private constant global holding `text` + '\0'.
     Equal texts share one global. Names: funcy.str.0, funcy.str.1, ... in
     first-use order. */
  ::mlir::FlatSymbolRefAttr internString(::llvm::StringRef text);

  /* Internal global of type `ty` initialised to zero (Globals section). */
  ::mlir::FailureOr<::mlir::LLVM::GlobalOp>
  createZeroGlobal(::mlir::Location loc, ::llvm::StringRef name,
                   ::mlir::Type ty);

  /* Function with an empty body region. Inserted before `anchor` if given,
     else at the end of the module. The caller builds the body. */
  ::mlir::FailureOr<::mlir::func::FuncOp>
  createFunc(::mlir::Location loc, ::llvm::StringRef name,
             ::mlir::FunctionType type, ::mlir::Operation *anchor = nullptr);

  /* Erases a symbol op and removes it from the table. */
  void eraseSymbol(::mlir::Operation *symbolOp);

private:
  ::mlir::LogicalResult claimName(::mlir::Location loc, ::llvm::StringRef name);
  void setInsertionPointFor(Section s);
  void registerInSection(Section s, ::mlir::Operation *op);

  ::mlir::ModuleOp module;
  const RuntimeAbi &abi;
  ::mlir::IRRewriter rewriter;
  ::mlir::SymbolTable symbols;
  std::array<::mlir::Operation *, static_cast<unsigned>(Section::Count)>
      sectionEnd{};
  ::llvm::StringMap<::mlir::FlatSymbolRefAttr> strings;
  unsigned nextString = 0;
};

} // namespace funcy