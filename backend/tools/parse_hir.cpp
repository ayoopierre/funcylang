#include <funcy/conversions/hirToFuncy.h>
#include <funcy/hir/JsonParser.h>
#include <funcy/hir/hirDump.h>

#include <llvm/ADT/StringRef.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/raw_ostream.h>
#include <mlir/IR/MLIRContext.h>
#include <mlir/IR/Verifier.h>

/*
  funcy-import: parse a .hir file and print the funcy MLIR module.

    funcy-import <file.hir> [--dump-hir] [--no-verify]

  --dump-hir   print the parsed HIR instead of MLIR
  --no-verify  print the module even if it fails verification (debugging)
*/
int main(int argc, char **argv) {
  ::llvm::StringRef path;
  bool dumpHir = false;
  bool verify = true;

  for (int i = 1; i < argc; ++i) {
    ::llvm::StringRef arg(argv[i]);
    if (arg == "--dump-hir")
      dumpHir = true;
    else if (arg == "--no-verify")
      verify = false;
    else if (path.empty() && !arg.starts_with("-"))
      path = arg;
    else {
      ::llvm::errs() << "unknown argument '" << arg << "'\n";
      return 1;
    }
  }

  if (path.empty()) {
    ::llvm::errs() << "usage: " << argv[0]
                   << " <file.hir> [--dump-hir] [--no-verify]\n";
    return 1;
  }

  auto buffer = ::llvm::MemoryBuffer::getFile(path);
  if (!buffer) {
    ::llvm::errs() << "failed to load '" << path
                   << "': " << buffer.getError().message() << '\n';
    return 1;
  }

  auto program = ::funcy::hir::parseProgram2((*buffer)->getBuffer(), path);
  if (!program) {
    ::llvm::errs() << ::llvm::toString(program.takeError()) << '\n';
    return 1;
  }

  if (dumpHir) {
    ::funcy::hir::dumpHirProgram(*program);
    return 0;
  }

  ::mlir::MLIRContext ctx;
  ::mlir::OwningOpRef<::mlir::ModuleOp> module =
      ::funcy::importHir(*program, ctx, path);
  if (!module)
    return 1;

  if (verify && ::mlir::failed(::mlir::verify(*module))) {
    ::llvm::errs() << "error: imported module failed verification\n";
    return 1;
  }

  module->print(::llvm::outs());
  ::llvm::outs() << '\n';
  return 0;
}
