#include "funcy/backend/TreeIR.h"

namespace funcy::tree {

const char *toString(ElementType type) {
  switch (type) {
  case ElementType::F32: return "f32";
  case ElementType::F64: return "f64";
  case ElementType::I64: return "i64";
  }
  return "unknown";
}

const char *toString(OpCode op) {
  switch (op) {
  case OpCode::Argument: return "argument";
  case OpCode::Constant: return "constant";
  case OpCode::Add: return "add";
  case OpCode::Multiply: return "multiply";
  }
  return "unknown";
}

} // namespace funcy::tree
