# Lit configuration for funcy backend tests. Run with `./test.sh lit`.
import os

import lit.formats

config.name = "funcy"
config.test_format = lit.formats.ShTest(execute_external=False)
config.suffixes = [".mlir", ".test"]
config.test_source_root = os.path.dirname(__file__)
config.excludes = ["lit.cfg.py", "Inputs"]

funcy_bin = lit_config.params.get("funcy_bin")
llvm_bin = lit_config.params.get("llvm_bin")
if not funcy_bin or not llvm_bin:
    lit_config.fatal("pass --param funcy_bin=<dir> --param llvm_bin=<dir>")

# Temporary files and results go to <build>/tests, never into the source tree.
config.test_exec_root = os.path.normpath(os.path.join(funcy_bin, os.pardir, "tests"))

config.environment["PATH"] = os.pathsep.join(
    [funcy_bin, llvm_bin, config.environment.get("PATH", "")])
config.substitutions.append(
    ("%examples", os.path.join(os.path.dirname(config.test_source_root), "examples", "hir")))
