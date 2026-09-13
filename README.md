# funcylang

The MLIR code-generation backend lives in [`backend/`](backend/README.md).
## Tensor intrinsics
1. Scalar addition
2. Scalar multiplication
3. Scalar division
4. Tensor addition
5. Tensor and scalar product
6. Tensor and tensor product
7. Tensor and tensor element-wise product
8. Transposition
9. Map - this takes a DAGable function and a tensor and applies DAGable fucntion to each element of a tensor. Backend will compile code of DAGable function, and will be executed per element
10. EnumerableAdd -> Similar to Map but diffrent DAGable function signature
11. Tensor concatenation
12. Tensor indexing

# Desgin notes
## Execution
The complete control-flow is done on the CPU. Front-end will generate largest possible DAGs of computational graph. For instance body of a lambda expression might be such DAG, which is some sequence of normal expressions with no
control flow code. Code is represented as a tree with nodes being expressions. Having certain branch we can collapse it into the DAG which can be dispatched to GPU. We can optimize the DAG itself for CPU/GPU dispatch. We basically
translate a sub-tree of DAGable expression into DAG computation. Additionally since we maintain cached values for lazy evaluation we need garbage-collector. The expression tree is maintained by each function. 
