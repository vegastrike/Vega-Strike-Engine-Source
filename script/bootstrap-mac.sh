#!/usr/bin/env bash
##
# bootstrap-mac.sh
#
# Installs the build dependencies for Vega Strike on macOS using Homebrew, and
# generates script/vega-env.sh, which the other scripts in this directory source
# in order to pick up the environment variables that Homebrew needs.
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

set -e

SCRIPT_PATH="$(dirname "${BASH_SOURCE[0]}")/vega-env-generate.sh"
if [ -f "${SCRIPT_PATH}" ] && [ -x "${SCRIPT_PATH}" ]; then
  # shellcheck source=script/vega-env-generate.sh
  . "${SCRIPT_PATH}"
else
  echo "Error locating vega-env-generate.sh"
  exit 3
fi

UPDATE_ALL_SYSTEM_PACKAGES="${1:-1}"

DETECT_MAC_OS_VERSION=$(sw_vers -productVersion | cut -f 1,2 -d '.')
echo "Detected macOS Version: ${DETECT_MAC_OS_VERSION}"

MAC_OS_NAME="UNKNOWN"
case "${DETECT_MAC_OS_VERSION}" in
  "10.13")
    MAC_OS_NAME="High_Sierra"
    echo "Unsupported Mac Version"
    exit 2
    ;;
  "10.14")
    MAC_OS_NAME="Mojave"
    echo "Unsupported Mac Version"
    exit 2
    ;;
  "10.15")
    MAC_OS_NAME="Catalina"
    echo "Unsupported Mac Version"
    exit 2
    ;;
  "11.*")
    MAC_OS_NAME="Big_Sur"
    echo "Unsupported Mac Version"
    exit 2
    ;;
  "12.*")
    MAC_OS_NAME="Monterey"
    echo "Unsupported Mac Version"
    exit 2
    ;;
  "13.0" | "13.1" | "13.2" | "13.3" | "13.4" | "13.5" | "13.6" | "13.7")
    MAC_OS_NAME="Ventura"
    ;;
  "14.0" | "14.1" | "14.2" | "14.3" | "14.4" | "14.5" | "14.6" | "14.7")
    MAC_OS_NAME="Sonoma"
    ;;
  "15.0" | "15.1" | "15.2" | "15.3" | "15.4" | "15.5" | "15.6" | "15.7" | "15.8")
    MAC_OS_NAME="Sequoia"
    ;;
  "26.0" | "26.1" | "26.2" | "26.3" | "26.4" | "26.5" | "26.6" | "26.7")
    MAC_OS_NAME="Tahoe"
    ;;
  *)
    echo "Unknown Mac Release: ${DETECT_MAC_OS_VERSION}"
    exit 1
    ;;
esac

echo "Detected macOS ${DETECT_MAC_OS_VERSION} - ${MAC_OS_NAME}"

# While we may be able to assume some other dependencies there does seem to be
# some changes between versions of MacOS on which are provided by default; so
# aside from the two above we should just go ahead and install everything ourselves.

if [ -z "${BUILD_WITH_PYTHON_VERSION}" ]; then
  BUILD_WITH_PYTHON_VERSION="3.14"
fi

## Ensure we're using the latest formula
if [ ${UPDATE_ALL_SYSTEM_PACKAGES} -eq 1 ]; then
  brew update
fi

# Install the stuff we know needs to get installed all the time
brew install \
  boost-python3 \
  jpeg-turbo \
  libpng \
  sdl2 \
  sdl2_image \
  ninja

# Reinstall some key items because it might be problematic otherwise
brew reinstall \
  libarchive

# Only install cmake if it isn't installed yet
brew ls --versions cmake || brew install cmake

# The following Apple-provided libraries are deprecated:
# * OpenGL as of macOS 10.14
# * GLUT as of macOS 10.9
brew install mesa-glu freeglut

# Keep these lines! Otherwise you will likely get PFNGL... not found errors.
ln -sfn "$(brew --prefix)/include/GL" "$(brew --prefix)/include/OpenGL"
ln -sfn "$(brew --prefix)/include/GL" "$(brew --prefix)/include/GLUT"

# MacOS 13+ needs Vorbis support
brew install vorbis-tools

# The Apple-provided OpenAL is deprecated as of macOS 10.15
brew install openal-soft freealut

# The following lines were moved over from script/cibuild

HOMEBREW_PREFIX="$(brew --prefix)"
HOMEBREW_BIN="${HOMEBREW_PREFIX}/bin"
HOMEBREW_PYTHON_BIN="$(brew --prefix python3@${BUILD_WITH_PYTHON_VERSION})/libexec/bin"

# NOTE: we do not support builds on MacOS ARM right now as there are some linker errors.
#   Any help in making those work would be appreciated.

echo "Build With Python Version: ${BUILD_WITH_PYTHON_VERSION}"
echo "          Homebrew Prefix: ${HOMEBREW_PREFIX}"
echo "             Homebrew Bin: ${HOMEBREW_BIN}"
echo "      Homebrew Python Bin: ${HOMEBREW_PYTHON_BIN}"

HOMEBREW_PYTHON_VERSION=$("${HOMEBREW_PYTHON_BIN}"/python${BUILD_WITH_PYTHON_VERSION} -c "import sys; print(f'{sys.version_info.major}.{sys.version_info.minor}')")
echo "  Detected Python Version: ${HOMEBREW_PYTHON_VERSION}"

# Ensure it uses the correct Python version
# Do not set PYTHONHOME or PYTHONPATH; otherwise some odd errors will come up as
# it's not necessary
HOMEBREW_PYTHON3_CFLAGS="$("${HOMEBREW_BIN}"/python${BUILD_WITH_PYTHON_VERSION}-config --cflags)"
HOMEBREW_PYTHON3_LDFLAGS="$("${HOMEBREW_BIN}"/python${BUILD_WITH_PYTHON_VERSION}-config --ldflags)"
echo "   Homebrew Python CFlags: ${HOMEBREW_PYTHON3_CFLAGS}"
echo "  Homebrew Python LDFlags: ${HOMEBREW_PYTHON3_LDFLAGS}"

HOMEBREW_LIBARCHIVE_PREFIX="$(brew --prefix libarchive)"
HOMEBREW_LIBARCHIVE_CFLAGS="-I${HOMEBREW_LIBARCHIVE_PREFIX}/include"
HOMEBREW_LIBARCHIVE_LDFLAGS="-L${HOMEBREW_LIBARCHIVE_PREFIX}/lib"
echo "   Homebrew LibArchive CFlags: ${HOMEBREW_LIBARCHIVE_CFLAGS}"
echo "  Homebrew LibArchive LDFlags: ${HOMEBREW_LIBARCHIVE_LDFLAGS}"

echo " ========================================================================"
echo " LIBARCHIVE DIAGNOSTIC"
echo " LIBARCHIVE path prefix: ${HOMEBREW_LIBARCHIVE_PREFIX}"
ls "${HOMEBREW_LIBARCHIVE_PREFIX}"

echo " LIBARCHIVE include: ${HOMEBREW_LIBARCHIVE_PREFIX}/include contents:"
ls "${HOMEBREW_LIBARCHIVE_PREFIX}"/include

echo " LIBARCHIVE lib: ${HOMEBREW_LIBARCHIVE_PREFIX}/lib contents:"
ls "${HOMEBREW_LIBARCHIVE_PREFIX}"/lib
echo " ========================================================================"

# The bootstrap scripts run as their own processes, so anything they export dies
# with them. Instead of exporting, they generate script/vega-env.sh: everything
# that can be calculated now is written out as a literal, and the handful of
# variables that must pick up whatever the sourcing shell already has - PATH,
# PKG_CONFIG_PATH, CFLAGS and LDFLAGS - are written so that their calculated
# value is prepended to the value fetched at source time.
vega_env_start_script "${VEGA_ENV_SCRIPT}" "script/bootstrap-mac.sh"

vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_PREFIX" "${HOMEBREW_PREFIX}"
vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_BIN" "${HOMEBREW_BIN}"
vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_PYTHON_BIN" "${HOMEBREW_PYTHON_BIN}"
vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_PYTHON_VERSION" "${HOMEBREW_PYTHON_VERSION}"
vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_PYTHON3_CFLAGS" "${HOMEBREW_PYTHON3_CFLAGS}"
vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_PYTHON3_LDFLAGS" "${HOMEBREW_PYTHON3_LDFLAGS}"
vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_LIBARCHIVE_PREFIX" "${HOMEBREW_LIBARCHIVE_PREFIX}"
vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_LIBARCHIVE_CFLAGS" "${HOMEBREW_LIBARCHIVE_CFLAGS}"
vega_env_add_export "${VEGA_ENV_SCRIPT}" "HOMEBREW_LIBARCHIVE_LDFLAGS" "${HOMEBREW_LIBARCHIVE_LDFLAGS}"

# Homebrew tooling needs to come first in the path search
vega_env_add_prepend_export "${VEGA_ENV_SCRIPT}" "PATH" "${HOMEBREW_BIN}:${HOMEBREW_PYTHON_BIN}" ":"

vega_env_add_prepend_export "${VEGA_ENV_SCRIPT}" "PKG_CONFIG_PATH" "${HOMEBREW_LIBARCHIVE_PREFIX}/lib/pkgconfig" ":"

# Homebrew needs certain flags set so its installation parts are found
vega_env_add_prepend_export "${VEGA_ENV_SCRIPT}" "CFLAGS" "-I${HOMEBREW_PREFIX}/include ${HOMEBREW_PYTHON3_CFLAGS} ${HOMEBREW_LIBARCHIVE_CFLAGS}" " "
vega_env_add_prepend_export "${VEGA_ENV_SCRIPT}" "LDFLAGS" "-L${HOMEBREW_PREFIX}/lib ${HOMEBREW_PYTHON3_LDFLAGS} ${HOMEBREW_LIBARCHIVE_LDFLAGS}" " "

echo "           Vega Strike Env: ${VEGA_ENV_SCRIPT}"
