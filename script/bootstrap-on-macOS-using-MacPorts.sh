#!/usr/bin/env bash
#====================================
# @file   : bootstrap-on-macOS-using-MacPorts.sh
# @brief  : installs dependencies for building Vega Strike on macOS using
#           MacPorts, and generates script/vega-env.sh
# @usage  : sudo ./script/bootstrap-on-macOS-using-MacPorts.sh
# @param  : none
#====================================
##
# bootstrap-on-macOS-using-MacPorts.sh
#
# Run this script with root privileges. I.e.:
#
# sudo ./script/bootstrap-on-macOS-using-MacPorts.sh
#
# Copyright (C) 2024-2026 Stephen G. Tuggy, David Wales,
# Benjamen R. Meyer, Roy Falk, Evert Vorster, and other Vega Strike contributors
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
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with Vega Strike. If not, see <https://www.gnu.org/licenses/>.

set -e

SCRIPT_PATH="$(dirname "${BASH_SOURCE[0]}")/vega-env-generate.sh"
if [ -f "${SCRIPT_PATH}" ] && [ -x "${SCRIPT_PATH}" ]; then
  # shellcheck source=script/vega-env-generate.sh
  . "${SCRIPT_PATH}"
else
  echo "Error locating vega-env-generate.sh"
  exit 3
fi

# When this list changes, change .github/parameters/setup-macports.yaml and README.md as well
port install python314 boost191+cmake_scripts+no_single+no_static+python314 libepoxy +quartz libsdl2 libsdl2_image libGLU freeglut openal-soft cmake expat libjpeg-turbo libpng libvorbis ninja libarchive

MacPorts_PREFIX_PATH="$(port -q prefix)"

echo "MacPorts_PREFIX_PATH=$MacPorts_PREFIX_PATH"

# Keep these lines! Otherwise you will likely get PFNGL... not found errors.
ln -sfn "$MacPorts_PREFIX_PATH/include/GL" "$MacPorts_PREFIX_PATH/include/OpenGL"
ln -sfn "$MacPorts_PREFIX_PATH/include/GL" "$MacPorts_PREFIX_PATH/include/GLUT"

MacPorts_BIN="${MacPorts_PREFIX_PATH}/bin"

# The bootstrap scripts run as their own processes, so anything they export dies
# with them. Instead of exporting, they generate script/vega-env.sh: everything
# that can be calculated now is written out as a literal, and the handful of
# variables that must pick up whatever the sourcing shell already has - PATH,
# PKG_CONFIG_PATH, CFLAGS and LDFLAGS - are written so that their calculated
# value is prepended to the value fetched at source time.
vega_env_start_script "${VEGA_ENV_SCRIPT}" "script/bootstrap-on-macOS-using-MacPorts.sh"

vega_env_add_export "${VEGA_ENV_SCRIPT}" "MacPorts_PREFIX_PATH" "${MacPorts_PREFIX_PATH}"

# MacPorts tooling needs to come first in the path search
vega_env_add_prepend_export "${VEGA_ENV_SCRIPT}" "PATH" "${MacPorts_BIN}" ":"

vega_env_add_prepend_export "${VEGA_ENV_SCRIPT}" "PKG_CONFIG_PATH" "${MacPorts_PREFIX_PATH}/lib/pkgconfig" ":"

vega_env_add_prepend_export "${VEGA_ENV_SCRIPT}" "CFLAGS" "-I${MacPorts_PREFIX_PATH}/include" " "
vega_env_add_prepend_export "${VEGA_ENV_SCRIPT}" "LDFLAGS" "-L${MacPorts_PREFIX_PATH}/lib" " "

echo "           Vega Strike Env: ${VEGA_ENV_SCRIPT}"
