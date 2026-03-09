add_mlir_dialect_library(MLIRRflowDialect
        Attributes.cpp
        Dialect.cpp
        Ops.cpp
        Types.cpp

    DEPENDS
        MLIRRflowIncGen

    LINK_LIBS PUBLIC
        MLIRIR
        MLIRParser
        MLIRSideEffectInterfaces
        MLIRRflowEnums
)
