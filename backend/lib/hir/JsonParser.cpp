#include "funcy/hir/JsonParser.h"
#include <cstdio>
#include <funcy/hir/AST.h>
#include <funcy/hir/Program.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/ErrorExtras.h>
#include <llvm/Support/JSON.h>
#include <utility>
#include <vector>

using namespace llvm;

namespace funcy::hir {

struct Expectation {
  std::function<bool(const json::Object &)> expectation;
  std::string failure_msg;
};

/* 
  TODO: Add template specialized factory for
  JSON parsing with appropriate assertions. We
  should not dynamic_cast since this is slow. However
  we can return appropriate type into ExprPtr if needed
  to strip type.
*/
static const struct Expectation noExpectation = {
    [](const json::Object &) { return true; }, ""};

static ExprPtr parseExpr(const json::Value &v, json::Path p,
                         const Expectation &expect) {
  const json::Object *o = v.getAsObject();
  if (!o) {
    p.report("expected expression");
    return nullptr;
  }

  if (!expect.expectation(*o)) {
    std::printf("Expectation not met: %s", expect.failure_msg.c_str());
    return nullptr;
  }

  auto kind = o->getString("expr");
  if (!kind) {
    p.field("expr").report("missing expr");
    return nullptr;
  }

  SrcLoc srcLoc{"{p.index()}"};
  return nullptr;
}

llvm::Expected<Program> parseProgram(llvm::StringRef json,
                                     llvm::StringRef fileName) {
  auto parsed = json::parse(json);
  if (!parsed)
    return parsed.takeError();

  json::Path::Root root_path(fileName);

  const json::Object *root = parsed->getAsObject();
  if (!root)
    return createStringError(
        "Error in file %s: Program root is not valid JSON\n", fileName.data());

  const json::Array *json_funcs = root->getArray("funcs");
  const json::Array *json_cafs = root->getArray("cafs");

  if (!json_funcs && !json_cafs)
    return createStringError(
        "Error in file %s: Program has to contain either functions or cafs\n",
        fileName.data());

  std::vector<FuncDefExpr> funcs{};
  std::vector<ExprPtr> cafs{};

  if (json_funcs) {
    for (const auto &v : *json_funcs) {
      /* Ensure assertion on non func expression */
      /* clang-format off */
      parseExpr(v, json::Path(root_path), (struct Expectation){
        [](const json::Object &o)
        { return o.getString("expr") != "func";},
        "func expression was expected"
      });
      /* clang-format off */
    }
  }

  if (json_cafs) {
    for (const auto &v : *json_cafs) {
      const json::Object *func = v.getAsObject();
      std::printf("func: %s\n", func->getString("name")->data());
    }
  }

  return Program{std::move(funcs), {}};
}
} // namespace funcy::hir