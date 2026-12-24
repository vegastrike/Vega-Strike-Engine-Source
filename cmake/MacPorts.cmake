##
# MacPorts.cmake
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

IF (DEFINED ENV{MacPorts_PREFIX_PATH} AND NOT "$ENV{MacPorts_PREFIX_PATH}" STREQUAL "")
    SET(CMAKE_PREFIX_PATH "$ENV{MacPorts_PREFIX_PATH}:${CMAKE_PREFIX_PATH}")
ELSE ()
    EXECUTE_PROCESS(COMMAND port -q prefix
            OUTPUT_VARIABLE MacPortsPrefixOut
            ERROR_VARIABLE MacPortsPrefixErr
            OUTPUT_STRIP_TRAILING_WHITESPACE
            COMMAND_ERROR_IS_FATAL ANY)
    SET(ENV{MacPorts_PREFIX_PATH} "${MacPortsPrefixOut}")
    SET(CMAKE_PREFIX_PATH "${MacPortsPrefixOut}:${CMAKE_PREFIX_PATH}")
ENDIF ()

SET(Boost_INCLUDE_DIR "$ENV{MacPorts_PREFIX_PATH}/libexec/boost/1.91/include" CACHE FILEPATH "Boost install directory")
SET(Boost_DIR "$ENV{MacPorts_PREFIX_PATH}/libexec/boost/1.91/lib/cmake/Boost-1.91.0" CACHE FILEPATH "Boost root directory")
