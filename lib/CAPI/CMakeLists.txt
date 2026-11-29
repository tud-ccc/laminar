add_mlir_library(RFlowCAPI SHARED
    RFlowPipelines.cpp

    LINK_COMPONENTS
    Core
    IRReader
    Support
    nativecodegen
    CodeGen
    Target
    MC

    LINK_LIBS PUBLIC
    # rflow dialect libraries
    RFlowIR
    RFlowTransforms
    RFlowCodeGen
    RFlowTargetReactionBodies
    RFlowTargetRFlowToReactorUC

    # qsrir dialect libraries
    QSRIRIR
    QSRIROptimizations

    # standard MLIR dialects and passes needed by the pipelines
    MLIRIR
    MLIRPass
    MLIRTransforms
    MLIRArithDialect
    MLIRArithToLLVM
    MLIRControlFlowDialect
    MLIRControlFlowToLLVM
    MLIRFuncDialect
    MLIRFuncToLLVM
    MLIRIndexToLLVM
    MLIRLLVMDialect
    MLIRMemRefDialect
    MLIRMemRefToLLVM
    MLIRReconcileUnrealizedCasts
    MLIRSCFDialect
    MLIRSCFToControlFlow
    MLIRSupport
    MLIRTargetLLVMIRImport
    MLIRTargetLLVMIRExport
    MLIRBuiltinToLLVMIRTranslation
    MLIRToLLVMIRTranslationRegistration
    MLIRDLTIDialect
    MLIRTransformUtils
    MLIRRegisterAllDialects
    MLIRRegisterAllPasses
)
