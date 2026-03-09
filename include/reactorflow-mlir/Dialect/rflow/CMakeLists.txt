add_custom_target(MLIRRflowIncGen)

mlir_gen_enums(Rflow)

add_subdirectory(IR)
add_subdirectory(Transforms)
