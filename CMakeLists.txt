#####################################
# Project-wide settings
#####################################
cmake_minimum_required(VERSION 3.15)

project(CAPIO-CL
        LANGUAGES CXX
        DESCRIPTION "Cross-Application Programmable IO - Coordination Language"
        VERSION 2.1.1
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED TRUE)
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Compiler flags
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -Wall -pedantic -O0")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)
include(GNUInstallDirs)

#####################################
# Options
#####################################
set(_CAPIO_CL_IS_TOP_LEVEL OFF)
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_CAPIO_CL_IS_TOP_LEVEL ON)
endif ()

option(CAPIO_CL_BUILD_TESTS "Build CAPIO-CL test suite" OFF)
option(BUILD_PYTHON_BINDINGS "Build python bindings for CAPIO-CL" OFF)
option(ENABLE_COVERAGE "Enable code coverage collection" FALSE)
option(ENABLE_COVERAGE_PIPELINE "Add dedicated target to execute and collect coverage" OFF)
option(BUILD_UTILS "Build CAPIO-CL utility binaries" OFF)
option(ADD_BUILDER "Add the ncurses based interactive builder to the utilities" ON)
option(CAPIO_CL_INSTALL "Install CAPIO-CL library, headers, and CMake package files" ${_CAPIO_CL_IS_TOP_LEVEL})

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options(-O0 -g)
endif ()

if (ENABLE_COVERAGE)
    message(STATUS "Building with code coverage instrumentation")
    add_compile_options(--coverage -O0 -g)
    add_link_options(--coverage)
endif ()

add_compile_options(-Wall -Wextra -Wpedantic)

#####################################
# External projects
#####################################

set(_CAPIO_CL_EXTERNAL_TOMLPLUSPLUS FALSE)
find_package(tomlplusplus QUIET)
if (TARGET tomlplusplus::tomlplusplus)
    set(_CAPIO_CL_EXTERNAL_TOMLPLUSPLUS TRUE)
    message(STATUS "Using pre-installed tomlplusplus")
else ()
    FetchContent_Declare(
            tomlplusplus
            GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
            GIT_TAG v3.4.0
    )
endif ()

set(_CAPIO_CL_EXTERNAL_JSONCONS FALSE)
find_package(jsoncons QUIET)
if (TARGET jsoncons)
    set(_CAPIO_CL_EXTERNAL_JSONCONS TRUE)
    message(STATUS "Using pre-installed jsoncons")
else ()
    FetchContent_Declare(
            jsoncons
            GIT_REPOSITORY https://github.com/danielaparker/jsoncons.git
            GIT_TAG v1.8.1
    )
    # JSONCONS build flags
    set(JSONCONS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(JSONCONS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(JSONCONS_BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
endif ()

set(_CAPIO_CL_EXTERNAL_YAMLCPP FALSE)
find_package(yaml-cpp QUIET)
if (TARGET yaml-cpp::yaml-cpp)
    set(_CAPIO_CL_EXTERNAL_YAMLCPP TRUE)
    message(STATUS "Using pre-installed yaml-cpp")
else ()
    # SOURCE_SUBDIR points nowhere so that only the sources are downloaded: they are compiled
    # into libcapio_cl, which then installs without an additional yaml-cpp library
    FetchContent_Declare(
            yaml-cpp
            GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
            GIT_TAG yaml-cpp-0.9.0
            SOURCE_SUBDIR sources-only
    )
endif ()

set(_CAPIO_CL_EXTERNAL_CALF FALSE)
find_package(CALF CONFIG QUIET)
if (CALF_FOUND AND COMMAND calf_enable_log)
    set(_CAPIO_CL_EXTERNAL_CALF TRUE)
    message(STATUS "Using pre-installed CALF")
else ()
    FetchContent_Declare(
            calf
            GIT_REPOSITORY https://github.com/High-Performance-IO/calf.git
            GIT_TAG v0.3.2
    )
endif ()

# Protobuf/absl back the CALF logger, which is only active in Debug builds
# (see calf_enable_log below). In Release they are neither used nor needed, so
# default CALF_PROTOBUF OFF to avoid fetching and compiling protobuf+absl.
# The option remains user-overridable via -DCALF_PROTOBUF=ON|OFF.
set(_CALF_PROTOBUF_DEFAULT ON)
if (CMAKE_BUILD_TYPE STREQUAL "Release")
    set(_CALF_PROTOBUF_DEFAULT OFF)
endif ()
option(CALF_PROTOBUF "Build the Google Protobuf C++ logging component. Fallback to JSON logging when turned OFF" ${_CALF_PROTOBUF_DEFAULT})
unset(_CALF_PROTOBUF_DEFAULT)

set(_CAPIO_CL_FETCH_DEPS)
if (NOT _CAPIO_CL_EXTERNAL_JSONCONS)
    list(APPEND _CAPIO_CL_FETCH_DEPS jsoncons)
endif ()
if (NOT _CAPIO_CL_EXTERNAL_TOMLPLUSPLUS)
    list(APPEND _CAPIO_CL_FETCH_DEPS tomlplusplus)
endif ()
if (NOT _CAPIO_CL_EXTERNAL_YAMLCPP)
    list(APPEND _CAPIO_CL_FETCH_DEPS yaml-cpp)
endif ()
if (NOT _CAPIO_CL_EXTERNAL_CALF)
    list(APPEND _CAPIO_CL_FETCH_DEPS calf)
endif ()
if (_CAPIO_CL_FETCH_DEPS)
    FetchContent_MakeAvailable(${_CAPIO_CL_FETCH_DEPS})
endif ()

if (BUILD_PYTHON_BINDINGS)
    find_package(pybind11 QUIET)
    if (TARGET pybind11::module)
        message(STATUS "Using pre-installed pybind11")
    else ()
        FetchContent_Declare(
                pybind11
                GIT_REPOSITORY https://github.com/pybind/pybind11.git
                GIT_TAG v3.0.1
        )
        FetchContent_MakeAvailable(pybind11)
    endif ()
endif ()

#####################################
# Encode CAPIO-CL JSON Schemas
#####################################

set(CAPIOCL_JSON_SCHEMAS_DIRECTORY "${CMAKE_BINARY_DIR}/schemas")
set(OUTPUT_HEADER "${CAPIOCL_JSON_SCHEMAS_DIRECTORY}/capio_cl_json_schemas.hpp")
file(GLOB SCHEMA_FILES "${CMAKE_CURRENT_SOURCE_DIR}/schema/*.json")

message(STATUS "Generating output header at ${OUTPUT_HEADER}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/schema/*.json")

file(MAKE_DIRECTORY ${CAPIOCL_JSON_SCHEMAS_DIRECTORY})
file(WRITE ${OUTPUT_HEADER} "// Bundled CAPIO-CL encoded JSON schemas\n")
file(APPEND ${OUTPUT_HEADER} "#pragma once\n\n")

foreach (SCHEMA_FILE ${SCHEMA_FILES})
    get_filename_component(SCHEMA_BASENAME ${SCHEMA_FILE} NAME)
    message(STATUS "Bundling CAPIO-CL schema: ${SCHEMA_BASENAME}")

    execute_process(
            COMMAND bash -c "echo ${SCHEMA_BASENAME} | sed 's/\\.json$//'"
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/schema
            OUTPUT_VARIABLE SCHEMA_NAME_RAW
            OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    string(REPLACE "." "_" SCHEMA_NAME "${SCHEMA_NAME_RAW}")

    execute_process(
            COMMAND bash -c
            "echo \"// CAPIO-CL version: ${SCHEMA_NAME_RAW}\" && \
             echo \"constexpr char schema_${SCHEMA_NAME}[] = R\\\"(\" && \
             cat \"${SCHEMA_BASENAME}\" && \
             echo \")\\\";\""
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/schema
            OUTPUT_VARIABLE HEXDATA
            RESULT_VARIABLE RES
    )

    if (NOT RES EQUAL 0)
        message(FATAL_ERROR "Failed to bundle ${SCHEMA_BASENAME}: exit ${RES}")
    endif ()

    file(APPEND ${OUTPUT_HEADER} "${HEXDATA}\n\n")
endforeach ()

message(STATUS "Generated header: ${OUTPUT_HEADER}")

#####################################
# Sources and headers
#####################################
file(GLOB_RECURSE CAPIO_SRC CONFIGURE_DEPENDS "src/*.cpp")
set(CAPIO_CL_HEADERS capiocl.hpp)

# Library target
add_library(libcapio_cl STATIC ${CAPIO_SRC} ${CAPIO_CL_HEADERS})


target_include_directories(libcapio_cl PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>"
        "$<BUILD_INTERFACE:${CAPIOCL_JSON_SCHEMAS_DIRECTORY}>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)
if (NOT _CAPIO_CL_EXTERNAL_JSONCONS)
    target_include_directories(libcapio_cl PUBLIC
            "$<BUILD_INTERFACE:${jsoncons_SOURCE_DIR}/include>"
    )
else ()
    target_link_libraries(libcapio_cl PUBLIC jsoncons)
endif ()
if (NOT _CAPIO_CL_EXTERNAL_TOMLPLUSPLUS AND DEFINED TOMLPLUSPLUS_SOURCE_DIR)
    target_include_directories(libcapio_cl PRIVATE
            "$<BUILD_INTERFACE:${TOMLPLUSPLUS_SOURCE_DIR}/include>"
    )
endif ()

target_link_libraries(libcapio_cl PRIVATE
        $<BUILD_INTERFACE:tomlplusplus::tomlplusplus>)

if (_CAPIO_CL_EXTERNAL_YAMLCPP)
    target_link_libraries(libcapio_cl PRIVATE yaml-cpp::yaml-cpp)
else ()
    file(GLOB _CAPIO_CL_YAMLCPP_SRC
            "${yaml-cpp_SOURCE_DIR}/src/*.cpp"
            "${yaml-cpp_SOURCE_DIR}/src/contrib/*.cpp"
    )
    target_sources(libcapio_cl PRIVATE ${_CAPIO_CL_YAMLCPP_SRC})
    set_source_files_properties(${_CAPIO_CL_YAMLCPP_SRC} PROPERTIES COMPILE_OPTIONS "-w")
    target_include_directories(libcapio_cl PRIVATE
            "$<BUILD_INTERFACE:${yaml-cpp_SOURCE_DIR}/include>"
    )
    target_compile_definitions(libcapio_cl PRIVATE YAML_CPP_STATIC_DEFINE)
endif ()

find_library(LIBANL anl)
if (LIBANL)
    target_link_libraries(libcapio_cl PRIVATE ${LIBANL})
endif ()


#####################################
# CAPIO-CL Utilities
#####################################

if (BUILD_UTILS)
    if (ADD_BUILDER)
        find_package(Curses)

        if (NOT CURSES_FOUND)
            message(FATAL_ERROR "ncurses not found. If you do not need the interactive builder, add -DADD_BUILDER=FALSE to cmake")
        endif ()
    endif ()

    FetchContent_Declare(
            args
            GIT_REPOSITORY https://github.com/Taywee/args.git
            GIT_TAG 6.4.7
    )

    set(ARGS_BUILD_EXAMPLE OFF CACHE INTERNAL "")
    set(ARGS_BUILD_UNITTESTS OFF CACHE INTERNAL "")
    FetchContent_MakeAvailable(args)

    add_executable(capiocl_utils utilities/capiocl-utils.cpp)
    set_target_properties(capiocl_utils PROPERTIES OUTPUT_NAME capiocl-utils)

    if (ADD_BUILDER)
        target_compile_definitions(capiocl_utils PRIVATE _INTERACTIVE_BUILDER)
        target_include_directories(capiocl_utils PRIVATE ${CURSES_INCLUDE_DIR})
        target_link_libraries(capiocl_utils PRIVATE ${CURSES_LIBRARIES})
    endif ()

    target_include_directories(capiocl_utils PRIVATE ${args_SOURCE_DIR})
    target_link_libraries(capiocl_utils PRIVATE libcapio_cl)

    # The tool embeds the schemas and links the library statically: the binary is self contained.
    if (SKBUILD)
        # pip install: the wheel puts it in the scripts directory, so it ends up in the PATH
        install(TARGETS capiocl_utils RUNTIME DESTINATION ${SKBUILD_SCRIPTS_DIR})
    elseif (CAPIO_CL_INSTALL)
        install(TARGETS capiocl_utils RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    endif ()
endif (BUILD_UTILS)

#####################################
# set CALF logger component name
#####################################
calf_enable_log(libcapio_cl $<IF:$<CONFIG:Debug>,ON,OFF>)
calf_set_component(libcapio_cl "capiocl")
calf_set_default_log_dir(libcapio_cl "./capiocl_logs")
# calf_enable_log already links calf::protobuf when logging is active in Debug.
# Only add it explicitly when the protobuf component exists (protobuf/absl compiled);
# otherwise Release builds link nothing extra.
if (CALF_PROTOBUF AND TARGET calf::protobuf)
    target_link_libraries(libcapio_cl PRIVATE calf::protobuf)
endif ()
if (DEFINED CALF_SOURCE_DIR)
    target_include_directories(libcapio_cl PRIVATE "$<BUILD_INTERFACE:${CALF_SOURCE_DIR}>")
endif ()

#####################################
# Install rules
#####################################
if (CAPIO_CL_INSTALL)
    include(CMakePackageConfigHelpers)

    set(_CAPIO_CL_NEED_CALF_DEP OFF)
    set(_CAPIO_CL_EXPORT_PACKAGE ON)
    if (CALF_PROTOBUF AND TARGET calf::protobuf)
        if (_CAPIO_CL_EXTERNAL_CALF)
            set(_CAPIO_CL_NEED_CALF_DEP ON)
        else ()
            # Fetched calf::protobuf is not in an export set; still install static lib & headers
            set(_CAPIO_CL_EXPORT_PACKAGE OFF)
            message(WARNING "CAPIO_CL_INSTALL=ON with fetched calf::protobuf: skipping CMake package export (use pre-installed CALF or set CALF_PROTOBUF=OFF for CAPIO-CLConfig.cmake export).")
        endif ()
    endif ()

    if (_CAPIO_CL_EXPORT_PACKAGE)
        install(TARGETS libcapio_cl
                EXPORT CAPIO-CLTargets
                ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
                LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        )
    else ()
        install(TARGETS libcapio_cl
                ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
                LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        )
    endif ()

    install(FILES capiocl.hpp
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(DIRECTORY capiocl
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
            FILES_MATCHING PATTERN "*.h"
    )
    if (NOT _CAPIO_CL_EXTERNAL_JSONCONS)
        install(DIRECTORY "${jsoncons_SOURCE_DIR}/include/"
                DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        )
    endif ()

    if (_CAPIO_CL_EXPORT_PACKAGE)
        set(_CAPIO_CL_CMAKE_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/CAPIO-CL")
        install(EXPORT CAPIO-CLTargets
                FILE CAPIO-CLTargets.cmake
                NAMESPACE CAPIO-CL::
                DESTINATION "${_CAPIO_CL_CMAKE_INSTALL_DIR}"
        )

        configure_package_config_file(
                "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CAPIO-CLConfig.cmake.in"
                "${CMAKE_CURRENT_BINARY_DIR}/CAPIO-CLConfig.cmake"
                INSTALL_DESTINATION "${_CAPIO_CL_CMAKE_INSTALL_DIR}"
        )
        write_basic_package_version_file(
                "${CMAKE_CURRENT_BINARY_DIR}/CAPIO-CLConfigVersion.cmake"
                VERSION "${PROJECT_VERSION}"
                COMPATIBILITY SameMajorVersion
        )
        install(FILES
                "${CMAKE_CURRENT_BINARY_DIR}/CAPIO-CLConfig.cmake"
                "${CMAKE_CURRENT_BINARY_DIR}/CAPIO-CLConfigVersion.cmake"
                DESTINATION "${_CAPIO_CL_CMAKE_INSTALL_DIR}"
        )
    endif ()
endif ()

#####################################
# Python bindings
#####################################
if (BUILD_PYTHON_BINDINGS)
    set(PYTHON_BIND_NAME _py_capio_cl)

    pybind11_add_module(${PYTHON_BIND_NAME}
            bindings/python_bindings.cpp
    )

    target_link_libraries(${PYTHON_BIND_NAME} PRIVATE
            libcapio_cl
    )

    target_include_directories(${PYTHON_BIND_NAME}
            PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )

    install(TARGETS _py_capio_cl DESTINATION py_capio_cl)
endif ()

#####################################
# Tests (only when built standalone)
#####################################
if (CAPIO_CL_BUILD_TESTS)

    find_package(CURL REQUIRED)

    message(STATUS "Building CAPIO-CL tests")

    find_package(GTest QUIET)
    if (TARGET GTest::gtest_main)
        message(STATUS "Using pre-installed GTest")
    else ()
        FetchContent_Declare(
                googletest
                GIT_REPOSITORY https://github.com/google/googletest.git
                GIT_TAG v1.14.0
        )

        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(googletest)
    endif ()

    add_executable(CAPIO_CL_tests tests/cpp/main.cpp)

    target_link_libraries(CAPIO_CL_tests PRIVATE
            libcapio_cl
            GTest::gtest_main
            CURL::libcurl
    )

    if (LIBANL)
        target_link_libraries(CAPIO_CL_tests PRIVATE ${LIBANL})
    endif ()

    target_include_directories(CAPIO_CL_tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/src
    )

    include(GoogleTest)
    gtest_discover_tests(CAPIO_CL_tests)

    #####################################
    # Copy JSON test files
    #####################################
    set(TEST_JSON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests/jsons")

    add_custom_command(
            TARGET CAPIO_CL_tests PRE_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "/tmp/capio_cl_jsons"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${TEST_JSON_DIR}"
            "/tmp/capio_cl_jsons"
            COMMENT "Copying JSON test files with full directory structure"
    )

    #####################################
    # Copy TOMLS test files
    #####################################
    set(TEST_TOMLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests/tomls")

    add_custom_command(
            TARGET CAPIO_CL_tests PRE_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "/tmp/capio_cl_tomls"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${TEST_TOMLS_DIR}"
            "/tmp/capio_cl_tomls"
            COMMENT "Copying TOMLS test files with full directory structure"
    )

    #####################################
    # Install rules for tests
    #####################################
    install(TARGETS CAPIO_CL_tests
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )

    #####################################
    # Target to execute tests
    #####################################
    add_custom_target(run_tests
            DEPENDS CAPIO_CL_tests
            COMMAND $<TARGET_FILE:CAPIO_CL_tests>
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            COMMENT "Executing CAPIO_CL_tests"
    )

endif ()

if (ENABLE_COVERAGE_PIPELINE)

    if (NOT (CAPIO_CL_BUILD_TESTS AND ENABLE_COVERAGE))
        message(FATAL_ERROR "Unable to add coverage pipeline when coverage and tests are not being built")
    endif ()

    find_program(LCOV_BIN lcov)
    find_program(GENHTML_BIN genhtml)

    if (NOT LCOV_BIN)
        message(FATAL_ERROR "lcov not found! Install lcov first.")
    endif ()

    if (NOT GENHTML_BIN)
        message(FATAL_ERROR "genhtml not found! Install lcov first.")
    endif ()

    message(STATUS "Adding coverage collection pipeline")

    # Output directories
    set(COVERAGE_DIR "${CMAKE_BINARY_DIR}/coverage")
    set(COVERAGE_INFO "${COVERAGE_DIR}/coverage.info")
    file(MAKE_DIRECTORY ${COVERAGE_DIR})

    # Run tests + collect coverage + generate HTML
    add_custom_target(generate_coverage
            DEPENDS run_tests
            COMMAND ${LCOV_BIN} --directory ${CMAKE_BINARY_DIR} --capture
            --ignore-errors inconsistent
            --ignore-errors negative
            ${GCOV_EXTRA_ARGS}
            --output-file ${COVERAGE_INFO}

            COMMAND ${LCOV_BIN}
            --remove ${COVERAGE_INFO}
            "*jsoncons*"
            "*yaml-cpp*"
            "/usr/include/*"
            "*googletest*"
            "*tests/*"
            ${COVERAGE_REMOVE_PATTERNS}
            --ignore-errors unused
            --ignore-errors inconsistent
            --output-file ${COVERAGE_INFO}

            COMMAND ${GENHTML_BIN} ${COVERAGE_INFO}
            --ignore-errors inconsistent
            --output-directory ${COVERAGE_DIR}

            COMMENT "Generating coverage report in ${COVERAGE_DIR}"
    )
endif ()
