################################################################################
# RFlowIncGen
#
# MLIR RFlow dialect generated includes.
################################################################################

add_custom_target(RFlowIncGen)

mlir_gen_enums(RFlow)

# Interfaces.
# add_subdirectory(Interfaces)
# Attributes, Dialect, Operations and Types.
add_subdirectory(IR)
# Passes
add_subdirectory(Transforms)
