set(LLVM_TARGET_DEFINITIONS LFDialect.td)
mlir_tablegen(LFDialect.h.inc -gen-dialect-decls -dialect=lf)
mlir_tablegen(LFDialect.cpp.inc -gen-dialect-defs -dialect=lf)
add_public_tablegen_target(LFDialectIncGen)

set(LLVM_TARGET_DEFINITIONS LFOps.td)
mlir_tablegen(LFOps.h.inc -gen-op-decls)
mlir_tablegen(LFOps.cpp.inc -gen-op-defs)
add_public_tablegen_target(LFOpsIncGen)