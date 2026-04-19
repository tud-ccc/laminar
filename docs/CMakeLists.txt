find_package(Doxygen)

if (DOXYGEN_FOUND)
    set(DOXYGEN_IN ${CMAKE_CURRENT_SOURCE_DIR}/doxygen.cfg.in)
    set(DOXYGEN_OUT ${CMAKE_CURRENT_BINARY_DIR}/doxygen.cfg)
    configure_file(${DOXYGEN_IN} ${DOXYGEN_OUT} @ONLY)

    # Resolve a sphinx-build command.
    # Prefer the configured Python virtual environment (Python3_EXECUTABLE) so
    # the correct interpreter is used regardless of the system PATH.
    # Fall back to a system-wide sphinx-build if Python3_EXECUTABLE is not set.
    if (Python3_EXECUTABLE)
        set(SPHINX_CMD ${Python3_EXECUTABLE} -m sphinx)
        message(STATUS "Sphinx will run via: ${Python3_EXECUTABLE} -m sphinx")
    else()
        find_program(SPHINX_BUILD_EXE sphinx-build)
        if (SPHINX_BUILD_EXE)
            set(SPHINX_CMD ${SPHINX_BUILD_EXE})
            message(STATUS "Sphinx will run via: ${SPHINX_BUILD_EXE}")
        endif()
    endif()

    if (SPHINX_CMD)
        configure_file(
            ${CMAKE_CURRENT_SOURCE_DIR}/conf.py.in
            ${CMAKE_CURRENT_BINARY_DIR}/conf.py
            @ONLY)

        configure_file(
            ${CMAKE_CURRENT_SOURCE_DIR}/index.rst
            ${CMAKE_CURRENT_BINARY_DIR}/index.rst
            COPYONLY)

        # Copy the root README and its logo into the build docs tree so Sphinx
        # can include them.  The image lives at docs/dpe-compiler.png relative
        # to the project root; html_extra_path in conf.py re-exports the docs/
        # subdirectory at that same relative path in the HTML output.
        configure_file(
            ${CMAKE_SOURCE_DIR}/README.md
            ${CMAKE_CURRENT_BINARY_DIR}/README.md
            COPYONLY)

        set(SPHINX_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/sphinx)

        add_custom_target(${PROJECT_NAME}-doc
            COMMAND ${DOXYGEN_EXECUTABLE} ${DOXYGEN_OUT}
            # Remove stale Exhale RST files so symbols dropped from the XML
            # do not leave orphaned pages that cause Breathe warnings.
            COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_CURRENT_BINARY_DIR}/api
            COMMAND ${SPHINX_CMD}
                    -b html
                    ${CMAKE_CURRENT_BINARY_DIR}
                    ${SPHINX_OUTPUT}
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "Generating documentation (Doxygen XML + Sphinx HTML)"
            VERBATIM)

        message(STATUS
            "Run 'cmake --build . --target ${PROJECT_NAME}-doc' to build docs")
    else()
        add_custom_target(${PROJECT_NAME}-doc
            COMMAND ${DOXYGEN_EXECUTABLE} ${DOXYGEN_OUT}
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "Generating Doxygen XML (sphinx not found)"
            VERBATIM)

        message(STATUS
            "sphinx not found — set Python3_EXECUTABLE or install sphinx-build")
    endif()

    add_dependencies(${PROJECT_NAME}-doc mlir-doc)
endif()
