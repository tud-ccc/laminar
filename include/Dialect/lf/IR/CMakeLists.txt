set(LLVM_TARGET_DEFINITIONS LFDialect.td)
mlir_tablegen(LFDialect.h.inc -gen-dialect-decls -dialect=lf)
mlir_tablegen(LFDialect.cpp.inc -gen-dialect-defs -dialect=lf)
add_public_tablegen_target(LFDialectIncGen)

set(LLVM_TARGET_DEFINITIONS LFOps.td)
mlir_tablegen(LFOps.h.inc -gen-op-decls)
mlir_tablegen(LFOps.cpp.inc -gen-op-defs)
add_public_tablegen_target(LFOpsIncGen)

set(LLVM_TARGET_DEFINITIONS LFTypes.td)
mlir_tablegen(LFTypes.h.inc -gen-typedef-decls -typedefs-dialect=lf)
mlir_tablegen(LFTypes.cpp.inc -gen-typedef-defs -typedefs-dialect=lf)
add_public_tablegen_target(LFTypesIncGen)

set(LLVM_TARGET_DEFINITIONS LFEnums.td)
mlir_tablegen(LFEnums.h.inc -gen-enum-decls)
mlir_tablegen(LFEnums.cpp.inc -gen-enum-defs)
add_public_tablegen_target(LFEnumsIncGen)

set(LLVM_TARGET_DEFINITIONS LFAttributes.td)
mlir_tablegen(LFAttributes.h.inc -gen-attrdef-decls -attrdefs-dialect=lf)
mlir_tablegen(LFAttributes.cpp.inc -gen-attrdef-defs -attrdefs-dialect=lf)
add_public_tablegen_target(LFAttributesIncGen)