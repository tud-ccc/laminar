################################################################################
# QSRIRIncGen
#
# MLIR QSRIR dialect generated includes.
################################################################################

add_custom_target(QSRIRIncGen)

# Attributes, Dialect and Operations.
add_subdirectory(IR)
# Passes
add_subdirectory(Transforms)
