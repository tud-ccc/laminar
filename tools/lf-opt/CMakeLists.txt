project(lf-opt)

add_llvm_executable(${PROJECT_NAME} lf-opt.cpp)

# get_property(dialect_libs GLOBAL PROPERTY MLIR_DIALECT_LIBS)
# get_property(conversion_libs GLOBAL PROPERTY MLIR_CONVERSION_LIBS)

target_link_libraries(lf-opt
    PRIVATE
    # ${dialect_libs}
    # ${conversion_libs}
    MLIRLFDialect
    MLIRArithDialect
    MLIRFuncDialect
    MLIRLFTransforms
    MLIROptLib
    MLIRParser
    MLIRPass
    MLIRTransforms
    MLIRSupport
    MLIRIR

)

llvm_update_compile_flags(lf-opt)
mlir_check_all_link_libraries(lf-opt)