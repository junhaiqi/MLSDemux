#!/bin/bash
#
# setup_dependencies.sh
# One-click setup script for building the HDF5 dependency required by MLSDemux.
#
# Usage:
#   chmod +x setup_dependencies.sh
#   ./setup_dependencies.sh
#
# This script will:
#   1. Compile HDF5 from extern/hdf5/ into extern/hdf5/build/
#   2. Install the pre-built VBZ HDF5 plugin into extern/hdf5/build/lib/
#

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
HDF5_SRC="${SCRIPT_DIR}/extern/hdf5"
HDF5_BUILD="${HDF5_SRC}/build"
VBZ_PLUGIN="${SCRIPT_DIR}/extern/vbz_plugin/libvbz_hdf_plugin.so"

echo "================================================"
echo "  MLSDemux Dependency Setup"
echo "================================================"
echo ""

# ── 1. Build HDF5 ─────────────────────────────────────────────────────────────
if [ -d "${HDF5_BUILD}/lib" ] && [ -f "${HDF5_BUILD}/lib/libhdf5.a" ]; then
    echo "[HDF5] Already built at ${HDF5_BUILD}"
    echo "       (Delete this directory to force a rebuild)"
else
    echo "[HDF5] Configuring and building from source ..."
    echo "       Source : ${HDF5_SRC}"
    echo "       Prefix : ${HDF5_BUILD}"
    echo ""

    cd "${HDF5_SRC}"

    # Clean any previous in-source build artifacts to avoid conflicts
    make distclean 2>/dev/null || true

    ./configure \
        --prefix="${HDF5_BUILD}" \
        --enable-shared \
        --enable-static \
        --enable-build-mode=production \
        --with-pic

    make -j"$(nproc)"
    make install

    echo ""
    echo "[HDF5] Build completed successfully."
fi

# ── 2. Install VBZ plugin ─────────────────────────────────────────────────────
echo ""
if [ -f "${HDF5_BUILD}/lib/libvbz_hdf_plugin.so" ]; then
    echo "[VBZ ] Plugin already installed."
else
    echo "[VBZ ] Installing pre-built VBZ plugin ..."
    if [ ! -f "${VBZ_PLUGIN}" ]; then
        echo "ERROR: Cannot find ${VBZ_PLUGIN}" >&2
        echo "       The VBZ plugin shared object is missing." >&2
        exit 1
    fi
    cp -v "${VBZ_PLUGIN}" "${HDF5_BUILD}/lib/libvbz_hdf_plugin.so"
fi

# ── 3. Verify ─────────────────────────────────────────────────────────────────
echo ""
echo "[VERIFY] Checking required files ..."
REQUIRED_FILES=(
    "${HDF5_BUILD}/include/hdf5.h"
    "${HDF5_BUILD}/lib/libhdf5.a"
    "${HDF5_BUILD}/lib/libvbz_hdf_plugin.so"
)

ALL_OK=true
for f in "${REQUIRED_FILES[@]}"; do
    if [ -f "$f" ]; then
        echo "  OK   : $f"
    else
        echo "  MISS : $f"
        ALL_OK=false
    fi
done

echo ""
if [ "$ALL_OK" = true ]; then
    echo "================================================"
    echo "  All dependencies are ready!"
    echo "  You can now build MLSDemux with:"
    echo ""
    echo "    mkdir build && cd build"
    echo "    cmake .."
    echo "    make -j\$(nproc)"
    echo "================================================"
    exit 0
else
    echo "================================================"
    echo "  ERROR: Some required files are missing."
    echo "================================================"
    exit 1
fi
