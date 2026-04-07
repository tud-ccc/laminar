include(AddMLIRPython)

# Specifies that all MLIR packages are co-located under the `MLIR_PYTHON_PACKAGE_PREFIX.`
# top level package (the API has been embedded in a relocatable way).
add_compile_definitions("MLIR_PYTHON_PACKAGE_PREFIX=${MLIR_PYTHON_PACKAGE_PREFIX}.")

################################################################################
# Sources
################################################################################

declare_mlir_python_sources(RFlowPythonSources)

declare_mlir_python_sources(RFlowPythonSources.SiteInit
    ADD_TO_PARENT RFlowPythonSources
    ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/mlir_rflow"
    SOURCES
        _mlir_libs/_site_initialize_0.py
)

declare_mlir_dialect_python_bindings(
    ADD_TO_PARENT RFlowPythonSources
    ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/mlir_rflow"
    TD_FILE dialects/RFlowOps.td
    SOURCES
        dialects/rflow.py
    DIALECT_NAME rflow
)

################################################################################
# Python extensions.
# The sources for these are all in lib/Bindings/Python, but since they have to
# be rebuilt for each package and integrate with the source setup here, we
# just reference them here instead of having ordered, cross package target
# dependencies.
################################################################################

set(PYTHON_SOURCE_DIR "${CMAKE_SOURCE_DIR}/lib/Bindings/Python")

declare_mlir_python_extension(RFlowPythonSources.NanobindExtension
    MODULE_NAME _mlirDialectsRFlow
    ADD_TO_PARENT RFlowPythonSources
    ROOT_DIR "${PYTHON_SOURCE_DIR}"
    PYTHON_BINDINGS_LIBRARY nanobind
    SOURCES
        DialectRFlow.cpp
    PRIVATE_LINK_LIBS
        LLVMSupport
    EMBED_CAPI_LINK_LIBS
        MLIRCAPIIR
        MLIRCAPIRFlow
)

################################################################################
# Common CAPI library
################################################################################

add_mlir_python_common_capi_library(RFlowPythonCAPI
    INSTALL_COMPONENT RFlowPythonModules
    INSTALL_DESTINATION ${MLIR_BINDINGS_PYTHON_INSTALL_PREFIX}/mlir_rflow/_mlir_libs
    OUTPUT_DIRECTORY "${MLIR_BINARY_DIR}/${MLIR_BINDINGS_PYTHON_INSTALL_PREFIX}/mlir_rflow/_mlir_libs"
    RELATIVE_INSTALL_ROOT "../../../.."
    DECLARED_SOURCES
        RFlowPythonSources
        MLIRPythonExtension.RegisterEverything
        MLIRPythonSources.Core
)

################################################################################
# Instantiation of all Python modules
################################################################################

set(StandalonePythonModules_ROOT_PREFIX "${MLIR_BINARY_DIR}/${MLIR_BINDINGS_PYTHON_INSTALL_PREFIX}")

add_mlir_python_modules(RFlowPythonModules
    ROOT_PREFIX "${StandalonePythonModules_ROOT_PREFIX}"
    INSTALL_PREFIX "${MLIR_BINDINGS_PYTHON_INSTALL_PREFIX}"
    DECLARED_SOURCES
        RFlowPythonSources
        MLIRPythonExtension.RegisterEverything
        MLIRPythonSources
    COMMON_CAPI_LINK_LIBS
        RFlowPythonCAPI
)
