add_mlir_dialect_library(MLIRLFTransforms
    Passes.cpp

    ADDITIONAL_HEADER_DIRS
    ${PROJECT_SOURCE_DIR}/include/Dialect/lf/Transforms

    DEPENDS
    LFTransformsIncGen

    LINK_LIBS PUBLIC
    MLIRLFDialect
    MLIRPass
    MLIRIR
)