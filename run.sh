#!/bin/bash
# Portable run script for MLSDemux-Final-Release
# This script automatically sets the required library paths and resolves the
# default model directory relative to this script, so you can run it from any
# working directory.

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export LD_LIBRARY_PATH="${SCRIPT_DIR}/extern/Pod5/lib:${SCRIPT_DIR}/extern/hdf5/build/lib:${LD_LIBRARY_PATH}"
export HDF5_PLUGIN_PATH="${SCRIPT_DIR}/extern/hdf5/build/lib"

# Check whether the user explicitly passed -p for the model path
HAS_P=false
for arg in "$@"; do
    if [ "$arg" = "-p" ]; then
        HAS_P=true
        break
    fi
done

if [ "$HAS_P" = false ]; then
    # Default model path is relative to this script (project root)
    exec "${SCRIPT_DIR}/build/MLSDemux" "$@" -p "${SCRIPT_DIR}/model"
else
    exec "${SCRIPT_DIR}/build/MLSDemux" "$@"
fi
