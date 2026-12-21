#!/usr/bin/env bash

##
# docker-entrypoint.sh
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

echo "-----------------------------------------"
echo "--- docker-entrypoint.sh | 2026-12-20 ---"
echo "-----------------------------------------"

#----------------------------------
# validate parameters
#----------------------------------

while [ $# -gt 0 ]; do
  case "$1" in
    --preset_name=*)
      preset_name="${1#*=}"
      ;;
    --preset-name=*)
      preset_name="${1#*=}"
      ;;
    --build_type=*)
      build_type="${1#*=}"
      ;;
    --build-type=*)
      build_type="${1#*=}"
      ;;
    *)
      printf "***************************\n"
      printf "* Error: Invalid argument.*\n"
      printf "***************************\n"
      exit 1
      ;;
  esac
  shift
done

echo "Re-run bootstrap"
SCRIPT_PATH="$(dirname "${BASH_SOURCE[0]}")/bootstrap"
if [ -f "${SCRIPT_PATH}" ] && [ -x "${SCRIPT_PATH}" ]; then
  $("${SCRIPT_PATH}") 0
else
  echo "Error locating bootstrap"
  exit 3
fi

if [ "$COMPILER" == "gcc" ]; then
  export CC=gcc
  export CXX=g++
elif [ "$COMPILER" == "clang" ]; then
  export CC=clang
  export CXX=clang++
fi

if [ -z "$preset_name" ] && [ -n "$PRESET_NAME" ]; then
  preset_name="${PRESET_NAME}"
fi

if [ -z "$build_type" ] && [ -n "$BUILD_TYPE" ]; then
  build_type="${BUILD_TYPE}"
fi

SCRIPT_PATH="$(dirname "${BASH_SOURCE[0]}")/build"
if [ -f "${SCRIPT_PATH}" ] && [ -x "${SCRIPT_PATH}" ]; then
  # shellcheck source=script/build
  "${SCRIPT_PATH}" --preset-name="${preset_name}" --build-type="${build_type}"
else
  echo "Error locating build"
  exit 3
fi

if [ $IS_RELEASE -eq 1 ]; then
  SCRIPT_PATH="$(dirname "${BASH_SOURCE[0]}")/package"
  if [ -f "${SCRIPT_PATH}" ] && [ -x "${SCRIPT_PATH}" ]; then
    # shellcheck source=script/package
    "${SCRIPT_PATH}" --preset-name="${preset_name}" --build-type="${build_type}"
  else
    echo "Error locating package"
    exit 3
  fi
else
  SCRIPT_PATH="$(dirname "${BASH_SOURCE[0]}")/script/test"
  if [ -f "${SCRIPT_PATH}" ] && [ -x "${SCRIPT_PATH}" ]; then
    # shellcheck source=script/test
    PYTHONUNBUFFERED=1 PYTHONDONTWRITEBYTECODE=1 "${SCRIPT_PATH}" --preset-name="${preset_name}" --build-type="${build_type}"
  else
    echo "Error locating script/test"
    exit 3
  fi
fi
