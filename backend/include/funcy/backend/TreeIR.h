#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace funcy::tree {

using NodeId = std::uint32_t;

enum class ElementType { F32, F64, I64 };
enum class OpCode { Argument, Constant, Add, Multiply };

struct TensorType {
  ElementType elementType = ElementType::F32;
  // An empty shape denotes a scalar. A negative dimension is dynamic.
  std::vector<std::int64_t> shape;
};

struct Node {
  NodeId id;
  OpCode op;
  TensorType type;
  std::vector<NodeId> inputs;
  double constantValue = 0.0;
  std::string debugName;
};

struct Function {
  std::string name;
  std::vector<Node> nodes;
  std::vector<NodeId> results;
};

struct Program { std::vector<Function> functions; };

const char *toString(ElementType type);
const char *toString(OpCode op);

} // namespace funcy::tree
