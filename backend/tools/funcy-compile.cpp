#include "funcy/backend/Compiler.h"

#include "llvm/Support/CommandLine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"
#include "mlir/IR/AsmState.h"

#include <optional>

using namespace llvm;

static cl::opt<std::string> input(cl::Positional, cl::desc("<Tree IR JSON file>"), cl::Required);
static cl::opt<std::string> emit("emit", cl::init("mlir"), cl::desc("Output kind: mlir"));
static cl::opt<std::string> target("target", cl::init("auto"), cl::desc("Target: auto, cpu, gpu"));

static std::optional<funcy::backend::Target> parseTarget(StringRef value) {
  if (value == "auto") return funcy::backend::Target::Auto;
  if (value == "cpu") return funcy::backend::Target::CPU;
  if (value == "gpu") return funcy::backend::Target::GPU;
  return std::nullopt;
}

int main(int argc, char **argv) {
  cl::ParseCommandLineOptions(argc, argv, "funcylang Tree IR compiler\n");
  if (emit != "mlir") { errs() << "only --emit=mlir is supported today\n"; return 1; }
  auto selectedTarget = parseTarget(target);
  if (!selectedTarget) { errs() << "unsupported target: " << target << "\n"; return 1; }
  auto buffer = MemoryBuffer::getFile(input);
  if (!buffer) { errs() << "cannot read " << input << ": " << buffer.getError().message() << "\n"; return 1; }
  auto program = funcy::backend::parseTreeIRJson(buffer.get()->getBuffer());
  if (!program) { logAllUnhandledErrors(program.takeError(), errs(), "Tree IR error: "); return 1; }
  // lowerToMLIR loads the small dialect set required by this initial compiler.
  // Register more dialects here only when parsing generic MLIR or loading
  // plugin-provided passes.
  mlir::MLIRContext context;
  auto module = funcy::backend::lowerToMLIR(*program, context);
  if (!module) { logAllUnhandledErrors(module.takeError(), errs(), "lowering error: "); return 1; }
  if (Error error = funcy::backend::runLoweringPipeline(**module, *selectedTarget, 2)) {
    logAllUnhandledErrors(std::move(error), errs(), "pipeline error: "); return 1;
  }
  (*module)->print(outs()); outs() << "\n";
  return 0;
}
