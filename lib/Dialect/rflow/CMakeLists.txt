add_subdirectory(IR)
add_subdirectory(Transforms)

add_library(MLIRRflowEnums OBJECT
    Enums.cpp
)
add_dependencies(MLIRRflowEnums MLIRRflowEnumsIncGen)
