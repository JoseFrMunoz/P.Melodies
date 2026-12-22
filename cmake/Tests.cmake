# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 JoseFrMunoz
# This file is part of P.Melodies. See LICENSE for the full license text.

file(GLOB_RECURSE PM_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h)

add_executable(Tests ${PM_TEST_SOURCES})
target_include_directories(Tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_link_libraries(Tests PRIVATE SharedCode Catch2::Catch2)

include(Catch)
catch_discover_tests(Tests
    DISCOVERY_MODE PRE_TEST
    PROPERTIES TIMEOUT 600)

# Tests compare floating-point samples for exact (bit-identical) equality on purpose. Set per source
# so it comes after JUCE's recommended warning flags on the command line.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(${PM_TEST_SOURCES} PROPERTIES COMPILE_OPTIONS -Wno-float-equal)
endif()

# The module information cards are generated from docs/dsp: fail when they fall out of date.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME "Module help cards match docs/dsp"
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/module_help.py --check)
endif()
