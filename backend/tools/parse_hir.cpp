#include <cstdio>
#include <funcy/hir/hirDump.h>
#include <funcy/hir/JsonParser.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/MemoryBuffer.h>

int main(int argc, char **argv) {
  if (argc != 2) {
    std::printf("Provide valid .hir file path\n");
    return 1;
  }

  auto buffer = llvm::MemoryBuffer::getFile(argv[1]);
  if(!buffer){
    std::printf("Failed to load file\n");
    return 1;
  }

  llvm::StringRef json(buffer->get()->getBuffer());
  auto program = funcy::hir::parseProgram2(json, argv[1]);

  if(!program){
    llvm::errs() << llvm::toString(program.takeError()) << '\n';
    return 1;
  }
  llvm::outs() << "Program parsed...\n";

  funcy::hir::dumpHirProgram(*program);

  return 0;
}