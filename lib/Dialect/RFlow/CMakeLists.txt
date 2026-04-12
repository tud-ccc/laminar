add_subdirectory(IR)
add_subdirectory(Transforms)

add_library(RFlowEnums OBJECT
    RFlowEnums.cpp
)
add_dependencies(RFlowEnums RFlowEnumsIncGen)
