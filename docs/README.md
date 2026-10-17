# General funcylang documentation
Funcylang is a functional language for tensor based operations. Key feature of the lanugage is to allow for accelerated tensor operations on key types as well as provide generic features of a programming lanugage. The idea is that largest possible portions of the code are compiled to the dataflow representation and due to functional-ness of the language optimization of such dataflow graphs can be very influential on complete program performance. Some language features however do not allow whole program to be represented as dataflow graph - therefore in such cases runtime, shall orchestrate execution of largest dataflow portions of the code to execute in efficent manner.

This abstraction shall also enable compilation for other backend that shall allow execution on acceleration hardware - currentlly core foucs is placed towards enabling compilation for CPU and GPU targets via MLIR lowerings.

The project is fundamentally split in two ways:
1. Functional frontend and semantic level optimization
2. MLIR backend with code-gen with focus on dataflow optimization and hardware intrinsics

## Functional frontend
This part of the project is responsible for parsing the Haslell like syntax with builtin tensors. The fundamental challenges that lay on this side are:
1. Type-checking - ensuring correctness of use of types in context in the language (in this case task may be complex due to requirement for tensor shapes)
2. Completing AST grouping largest possible expressions to dataflow graphs - program semantics shall allow compiler to build largest expressions that can be represented in dataflow manner. Block that may seperate those are for instance conditional blocks that change program flow or unbound-recursion.
3. Checking for recursion for tensor maps - functions (and more coplex structures like monads and so on) may be applied to tensors. Due to hardware constraints recursion may not be efficientlly mapped to hardware therefore maps which are supposed to be parralized or vectorised, are required to have bounded recursion. On the type-checking level this requires compiler to validate functions applied to tensors to ensure that no recurison is used. In case of recursion the fallback shall be direct CPU execution, which defeats purpose of dataflow optimization and efficeint hardware execution.

**Note** - types in the program may be extended to tensors of more advanced types.
**Note** - in current configuation frontend provides predefined IR handoff, with no DAG extraction. This requirment may be moved as backend responsibility.

## MLIR backend
After compilation program shall be represented as a graph of nodes acting as a control flow graph. Each node shall have effectful DAG reprezenting calculations to be done in this node. The input tensors (or other objects) of this node are processed in the dataflow and movement to another node is done based on results of this pipeline. The responsibility of the backend is to optimize DAGs that represent the computations, generate appropriate code for them as well as providing runtime (as well via CPU codegen) that shall perform transfer of control (traversal of control flow graph) and provide key IO features. At point of the backend the global program semantics are not taken into account - all information shall be provided from the level above - backend optimization is done out-of-context of global program structure and optimization is focused on DAG level efficiency.

**Note** - in the future, additional feature may add speculative execution of control flow blocks if certain critirion are met (mainly sufficient statisitical datum as well as appropriate HW usage that shall not influence execution of current code flow block).