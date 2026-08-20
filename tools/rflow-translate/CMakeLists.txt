project(rflow-translate)

add_executable(${PROJECT_NAME}
    rflow-translate.cpp
)

get_property(dialect_libs GLOBAL PROPERTY MLIR_DIALECT_LIBS)
get_property(translation_libs GLOBAL PROPERTY MLIR_TRANSLATION_LIBS)
get_property(conversion_libs GLOBAL PROPERTY MLIR_CONVERSION_LIBS)
get_property(extension_libs GLOBAL PROPERTY MLIR_EXTENSION_LIBS)
get_property(dependency_libs GLOBAL PROPERTY CINM_DEPENDENCY_LIBS)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
    -Wl,$<IF:$<PLATFORM_ID:Darwin>,,--start-group>
    MLIROptLib
    ${dialect_libs}
    ${translation_libs}
    ${conversion_libs}
    ${extension_libs}
    ${dependency_libs}
    RFlowTargetDumpReactors
    RFlowTargetReactorUC
    MLIRRegisterAllPasses
    MLIRRegisterAllDialects
    MLIRRegisterAllExtensions
    LLVMSupport
    -Wl,$<IF:$<PLATFORM_ID:Darwin>,,--end-group>
)
