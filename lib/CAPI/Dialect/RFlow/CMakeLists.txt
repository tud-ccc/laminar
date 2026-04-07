add_mlir_upstream_c_api_library(MLIRCAPIRFlow
        RFlow.cpp
    LINK_LIBS PUBLIC
        MLIRCAPIIR
        RFlowIR
)
