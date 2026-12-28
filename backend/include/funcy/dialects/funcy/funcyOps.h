#pragma once

#include "funcyDialect.h"
#include "funcyTypes.h"
#include "funcyAttrs.h"

#include <mlir/IR/OpDefinition.h>
#include <mlir/IR/OpImplementation.h>
#include <mlir/IR/SymbolTable.h>
#include <mlir/IR/RegionKindInterface.h>

#include <mlir/Bytecode/BytecodeOpInterface.h>

#include <mlir/Interfaces/SideEffectInterfaces.h>
#include <mlir/Interfaces/InferTypeOpInterface.h>
#include <mlir/Interfaces/CallInterfaces.h>
#include <mlir/Interfaces/FunctionInterfaces.h>
#include <mlir/Interfaces/ControlFlowInterfaces.h>

#include <mlir/Dialect/LLVMIR/LLVMDialect.h>

/* Custom builder dependency */
#include "mlir/Dialect/Func/IR/FuncOps.h"

#define GET_OP_CLASSES
#include <funcy/dialects/funcy/FuncyOps.h.inc>
