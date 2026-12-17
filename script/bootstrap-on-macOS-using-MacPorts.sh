#!/usr/bin/env bash
#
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

# When this list changes, change .github/parameters/setup-macports.yaml as well
port install python314 boost191+cmake_scripts+no_single+no_static+python314 glib2 +quartz libepoxy +quartz SDL3 SDL3_image libGLU freeglut openal-soft cmake expat libjpeg-turbo libpng libvorbis ninja libarchive

export MacPorts_PREFIX_PATH="/opt/local/"

echo "MacPorts_PREFIX_PATH=$MacPorts_PREFIX_PATH"

# Keep these lines! Otherwise you will likely get PFNGL... not found errors.
ln -sfn "$MacPorts_PREFIX_PATH/include/GL" "$MacPorts_PREFIX_PATH/include/OpenGL"
ln -sfn "$MacPorts_PREFIX_PATH/include/GL" "$MacPorts_PREFIX_PATH/include/GLUT"
