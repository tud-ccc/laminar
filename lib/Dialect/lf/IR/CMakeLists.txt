add_mlir_dialect_library(MLIRLFDialect
    LFDialect.cpp
    LFOps.cpp
    LFTypes.cpp
    LFEnums.cpp
    LFAttributes.cpp

    ADDITIONAL_HEADER_DIRS
   ${PROJECT_SOURCE_DIR}/include/Dialect/lf/IR

    DEPENDS
    LFDialectIncGen
    LFOpsIncGen
    LFTypesIncGen
    LFEnumsIncGen
    LFAttributesIncGen

    LINK_LIBS PUBLIC
    MLIRIR
)
