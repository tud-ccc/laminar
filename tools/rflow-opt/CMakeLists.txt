# ###############################################################################
# rflow-opt
#
# The rflow-mlir optimizer driver.
# ###############################################################################

project(rflow-opt)

add_executable(${PROJECT_NAME}
    rflow-opt.cpp
)

target_compile_options(${PROJECT_NAME} PRIVATE -fno-rtti)

# Link all standard MLIR dialect and conversion libs.
get_property(dialect_libs GLOBAL PROPERTY MLIR_DIALECT_LIBS)
get_property(conversion_libs GLOBAL PROPERTY MLIR_CONVERSION_LIBS)
target_link_libraries(${PROJECT_NAME}
    PRIVATE
    ${dialect_libs}
    ${conversion_libs}

    MLIROptLib
    MLIRTransforms
    MLIRRegisterAllDialects
    MLIRRegisterAllPasses
    QSRIROptimizations
    RHPALIR
)
