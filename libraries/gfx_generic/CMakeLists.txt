##
# CMakeLists.txt
#
# Vega Strike - Space Simulation, Combat and Trading
# Copyright (C) 2001-2026 The Vega Strike Contributors:
# Project creator: Daniel Horn
# Original development team: As listed in the AUTHORS file
# Current development team: Roy Falk, Benjamen R. Meyer, Stephen G. Tuggy
#
# https://github.com/vegastrike/Vega-Strike-Engine-Source
#
# This file is part of Vega Strike.
#
# Vega Strike is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# Vega Strike is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with Vega Strike.  If not, see <https://www.gnu.org/licenses/>.
#

MESSAGE(STATUS "PROCESSING DIRECTORY: ${CMAKE_CURRENT_SOURCE_DIR}")

ADD_LIBRARY(vegastrike_gfx_generic STATIC
        texture_manager.cpp
        texture_manager_load.cpp
        texture_manager.h
        boltdrawmanager.cpp
        boltdrawmanager.h
        cockpit_generic.cpp
        cockpit_generic.h
        lerp.cpp
        lerp.h
        matrix.cpp
        matrix.h
        mesh_bxm.cpp
        mesh_bxm.h
        mesh_poly.cpp
        mesh_xml.cpp
        mesh_xml.h
        mesh.cpp
        mesh.h
        quaternion.cpp
        quaternion.h
        soundcontainer_generic.cpp
        soundcontainer_generic.h
        sphere_generic.cpp
        sphere.h
        tvector.cpp
        tvector.h
        vec.h
        mesh_io.h
)

SET_PROPERTY(TARGET vegastrike_gfx_generic PROPERTY POSITION_INDEPENDENT_CODE TRUE)

TARGET_COMPILE_DEFINITIONS(vegastrike_gfx_generic PUBLIC "BOOST_ALL_DYN_LINK" "$<$<CONFIG:Debug>:BOOST_DEBUG_PYTHON>")
IF (WIN32)
    TARGET_COMPILE_DEFINITIONS(vegastrike_gfx_generic PUBLIC BOOST_USE_WINAPI_VERSION=0x0A00)
    TARGET_COMPILE_DEFINITIONS(vegastrike_gfx_generic PUBLIC _WIN32_WINNT=0x0A00)
    TARGET_COMPILE_DEFINITIONS(vegastrike_gfx_generic PUBLIC WINVER=0x0A00)
    TARGET_COMPILE_DEFINITIONS(vegastrike_gfx_generic PUBLIC "$<$<CONFIG:Debug>:Py_DEBUG>")
ENDIF()

TARGET_INCLUDE_DIRECTORIES(vegastrike_gfx_generic SYSTEM PRIVATE ${TST_INCLUDES})
TARGET_INCLUDE_DIRECTORIES(vegastrike_gfx_generic PRIVATE
        # VS engine headers
        ${Vega_Strike_SOURCE_DIR}
        ${Vega_Strike_SOURCE_DIR}/engine
        ${Vega_Strike_SOURCE_DIR}/engine/src
        # Library Headers
        ${Vega_Strike_SOURCE_DIR}/libraries
        # CMake Artifacts
        ${Vega_Strike_BINARY_DIR}
        ${Vega_Strike_BINARY_DIR}/src
        ${Vega_Strike_BINARY_DIR}/engine
        ${Vega_Strike_BINARY_DIR}/engine/src
)

IF (USE_GTEST)
    SET(TEST_NAME ${PROJECT_NAME}_gfx_generic_tests)
    ADD_EXECUTABLE(
        ${TEST_NAME}
        tests/texture_manager_tests.cpp
    )
    TARGET_INCLUDE_DIRECTORIES(${TEST_NAME} SYSTEM PRIVATE ${TST_INCLUDES})
    TARGET_INCLUDE_DIRECTORIES(${TEST_NAME} PRIVATE
        ${Vega_Strike_SOURCE_DIR}
        ${Vega_Strike_SOURCE_DIR}/engine
        ${Vega_Strike_SOURCE_DIR}/engine/src
        ${Vega_Strike_SOURCE_DIR}/libraries
        ${Vega_Strike_BINARY_DIR}
        ${Vega_Strike_BINARY_DIR}/src
        ${Vega_Strike_BINARY_DIR}/engine
        ${Vega_Strike_BINARY_DIR}/engine/src
    )
    SET_TARGET_PROPERTIES(${TEST_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${Vega_Strike_BINARY_DIR}/)

    SET_PROPERTY(TARGET ${TEST_NAME} PROPERTY POSITION_INDEPENDENT_CODE TRUE)
    TARGET_LINK_LIBRARIES(
        ${TEST_NAME}
        gtest_main
        vegastrike_gfx_generic
    )

    INCLUDE(GoogleTest)
    gtest_discover_tests(${TEST_NAME} PROPERTIES DISCOVERY_TIMEOUT 30)
ENDIF (USE_GTEST)
