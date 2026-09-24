project(rflow-translate)

add_executable(${PROJECT_NAME}
    rflow-translate.cpp
)

get_property(dialect_libs GLOBAL PROPERTY MLIR_DIALECT_LIBS)
get_property(translation_libs GLOBAL PROPERTY MLIR_TRANSLATION_LIBS)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
    RFlowTargetDumpReactors
    RFlowTargetRFlowToReactorUC
    RFlowTargetReactionBodies
    ${dialect_libs}
    ${translation_libs}
)
