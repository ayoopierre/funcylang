#include "funcy/backend/Compiler.h"

#include "llvm/ADT/DenseMap.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Builders.h"
#include "mlir/Pass/PassManager.h"

using namespace mlir;
using namespace funcy;

namespace {

Type typeFor(const tree::TensorType &type, MLIRContext *context) {
  Type element;
  switch (type.elementType) {
  case tree::ElementType::F32: element = Float32Type::get(context); break;
  case tree::ElementType::F64: element = Float64Type::get(context); break;
  case tree::ElementType::I64: element = IntegerType::get(context, 64); break;
  }
  // Tensor lowering is the next extension point. Scalars use arith directly.
  return type.shape.empty() ? element : RankedTensorType::get(type.shape, element);
}

} // namespace

llvm::Expected<OwningOpRef<ModuleOp>> funcy::backend::lowerToMLIR(
    const tree::Program &program, MLIRContext &context) {
  context.loadDialect<func::FuncDialect, arith::ArithDialect>();
  OpBuilder builder(&context);
  auto module = ModuleOp::create(builder.getUnknownLoc());
  builder.setInsertionPointToStart(module.getBody());

  for (const tree::Function &source : program.functions) {
    SmallVector<Type> argumentTypes;
    SmallVector<Type> resultTypes;
    llvm::DenseMap<tree::NodeId, const tree::Node *> nodes;
    for (const tree::Node &node : source.nodes) nodes[node.id] = &node;
    for (const tree::Node &node : source.nodes)
      if (node.op == tree::OpCode::Argument)
        argumentTypes.push_back(typeFor(node.type, &context));
    for (tree::NodeId id : source.results) {
      auto found = nodes.find(id);
      if (found == nodes.end()) return llvm::createStringError(llvm::inconvertibleErrorCode(), "function result references unknown node %u", id);
      resultTypes.push_back(typeFor(found->second->type, &context));
    }
    auto functionType = builder.getFunctionType(argumentTypes, resultTypes);
    auto function = builder.create<func::FuncOp>(builder.getUnknownLoc(), source.name, functionType);
    Block *entry = function.addEntryBlock();
    builder.setInsertionPointToStart(entry);
    llvm::DenseMap<tree::NodeId, Value> values;
    unsigned argumentIndex = 0;
    for (const tree::Node &node : source.nodes) {
      Type type = typeFor(node.type, &context);
      if (!type.isIntOrFloat())
        return llvm::createStringError(llvm::inconvertibleErrorCode(), "tensor node %u is not implemented yet", node.id);
      switch (node.op) {
      case tree::OpCode::Argument:
        values[node.id] = entry->getArgument(argumentIndex++);
        break;
      case tree::OpCode::Constant:
        values[node.id] = llvm::isa<FloatType>(type)
          ? builder.create<arith::ConstantOp>(builder.getUnknownLoc(), type, builder.getFloatAttr(type, node.constantValue)).getResult()
          : builder.create<arith::ConstantOp>(builder.getUnknownLoc(), type, builder.getIntegerAttr(type, static_cast<std::int64_t>(node.constantValue))).getResult();
        break;
      case tree::OpCode::Add:
      case tree::OpCode::Multiply: {
        if (node.inputs.size() != 2) return llvm::createStringError(llvm::inconvertibleErrorCode(), "%s node %u needs exactly two inputs", tree::toString(node.op), node.id);
        Value lhs = values.lookup(node.inputs[0]), rhs = values.lookup(node.inputs[1]);
        if (!lhs || !rhs) return llvm::createStringError(llvm::inconvertibleErrorCode(), "node %u has an unknown or forward input", node.id);
        if (llvm::isa<FloatType>(type))
          values[node.id] = node.op == tree::OpCode::Add
            ? builder.create<arith::AddFOp>(builder.getUnknownLoc(), lhs, rhs).getResult()
            : builder.create<arith::MulFOp>(builder.getUnknownLoc(), lhs, rhs).getResult();
        else
          values[node.id] = node.op == tree::OpCode::Add
            ? builder.create<arith::AddIOp>(builder.getUnknownLoc(), lhs, rhs).getResult()
            : builder.create<arith::MulIOp>(builder.getUnknownLoc(), lhs, rhs).getResult();
        break;
      }
      }
    }
    SmallVector<Value> results;
    for (tree::NodeId id : source.results) results.push_back(values.lookup(id));
    builder.create<func::ReturnOp>(builder.getUnknownLoc(), results);
    builder.setInsertionPointAfter(function);
  }
  return OwningOpRef<ModuleOp>(module);
}

llvm::Error funcy::backend::runLoweringPipeline(ModuleOp module, Target target, int optimizationLevel) {
  (void)target;
  (void)optimizationLevel;
  PassManager manager(module.getContext());
  manager.enableVerifier(true);
  // Add canonicalization, CSE, bufferization, and target conversions here.
  // CPU: linalg -> scf/affine -> llvm. GPU: linalg -> gpu -> nvvm/rocdl.
  if (failed(manager.run(module)))
    return llvm::createStringError(llvm::inconvertibleErrorCode(), "MLIR lowering pipeline failed");
  return llvm::Error::success();
}

const char *funcy::backend::toString(Target target) {
  switch (target) { case Target::Auto: return "auto"; case Target::CPU: return "cpu"; case Target::GPU: return "gpu"; }
  return "unknown";
}
