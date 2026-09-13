#include "funcy/backend/Compiler.h"

#include "llvm/Support/JSON.h"

using namespace llvm;
using namespace funcy;

namespace {

Expected<tree::ElementType> parseElementType(StringRef text) {
  if (text == "f32") return tree::ElementType::F32;
  if (text == "f64") return tree::ElementType::F64;
  if (text == "i64") return tree::ElementType::I64;
  return createStringError(inconvertibleErrorCode(), "unsupported element type: %s", text.str().c_str());
}

Expected<tree::OpCode> parseOp(StringRef text) {
  if (text == "argument") return tree::OpCode::Argument;
  if (text == "constant") return tree::OpCode::Constant;
  if (text == "add") return tree::OpCode::Add;
  if (text == "multiply") return tree::OpCode::Multiply;
  return createStringError(inconvertibleErrorCode(), "unsupported Tree IR op: %s", text.str().c_str());
}

Error require(bool condition, StringRef message) {
  return condition ? Error::success() : createStringError(inconvertibleErrorCode(), message);
}

} // namespace

Expected<tree::Program> funcy::backend::parseTreeIRJson(StringRef source) {
  Expected<json::Value> parsed = json::parse(source);
  if (!parsed) return parsed.takeError();
  const json::Object *root = parsed->getAsObject();
  if (!root) return createStringError(inconvertibleErrorCode(), "Tree IR root must be an object");
  const json::Array *functions = root->getArray("functions");
  if (!functions) return createStringError(inconvertibleErrorCode(), "missing functions array");

  tree::Program program;
  for (const json::Value &functionValue : *functions) {
    const json::Object *object = functionValue.getAsObject();
    if (!object) return createStringError(inconvertibleErrorCode(), "function must be an object");
    auto name = object->getString("name");
    const json::Array *nodes = object->getArray("nodes");
    const json::Array *results = object->getArray("results");
    if (Error error = require(name && nodes && results, "function needs name, nodes, and results")) return std::move(error);
    tree::Function function{std::string(*name), {}, {}};

    for (const json::Value &nodeValue : *nodes) {
      const json::Object *nodeObject = nodeValue.getAsObject();
      if (!nodeObject) return createStringError(inconvertibleErrorCode(), "node must be an object");
      auto id = nodeObject->getInteger("id");
      auto op = nodeObject->getString("op");
      auto element = nodeObject->getString("element_type");
      if (Error error = require(id && op && element, "node needs id, op, and element_type")) return std::move(error);
      auto parsedOp = parseOp(*op); if (!parsedOp) return parsedOp.takeError();
      auto parsedElement = parseElementType(*element); if (!parsedElement) return parsedElement.takeError();
      tree::Node node{static_cast<tree::NodeId>(*id), *parsedOp, {*parsedElement, {}}, {}};
      if (auto value = nodeObject->getNumber("value")) node.constantValue = *value;
      if (auto debugName = nodeObject->getString("name")) node.debugName = std::string(*debugName);
      if (const json::Array *shape = nodeObject->getArray("shape"))
        for (const json::Value &dimension : *shape) {
          auto integer = dimension.getAsInteger();
          if (!integer) return createStringError(inconvertibleErrorCode(), "shape dimensions must be integers");
          node.type.shape.push_back(*integer);
        }
      if (const json::Array *inputs = nodeObject->getArray("inputs"))
        for (const json::Value &input : *inputs) {
          auto integer = input.getAsInteger();
          if (!integer) return createStringError(inconvertibleErrorCode(), "inputs must be node ids");
          node.inputs.push_back(static_cast<tree::NodeId>(*integer));
        }
      function.nodes.push_back(std::move(node));
    }
    for (const json::Value &result : *results) {
      auto integer = result.getAsInteger();
      if (!integer) return createStringError(inconvertibleErrorCode(), "results must be node ids");
      function.results.push_back(static_cast<tree::NodeId>(*integer));
    }
    program.functions.push_back(std::move(function));
  }
  return program;
}
