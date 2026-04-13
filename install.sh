#!/bin/bash
#
# install.sh
# Build MLSDemux from source, including its HDF5 dependency.
#
# Usage:
#   chmod +x install.sh
#   ./install.sh
#

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"

echo "================================================"
echo "  MLSDemux Source Installer"
echo "================================================"
echo ""

# ── 1. Build HDF5 dependency ──────────────────────────────────────────────────
echo "[1/3] Setting up HDF5 dependency ..."
cd "${SCRIPT_DIR}"
if [ -x "./setup_dependencies.sh" ]; then
    ./setup_dependencies.sh
else
    echo "ERROR: setup_dependencies.sh not found or not executable." >&2
    exit 1
fi

# ── 2. Configure with CMake ───────────────────────────────────────────────────
echo ""
echo "[2/3] Configuring MLSDemux with CMake ..."
if [ -d "${BUILD_DIR}" ]; then
    echo "       Removing existing build directory ..."
    rm -rf "${BUILD_DIR}"
fi
mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"
cmake ..

# ── 3. Compile ────────────────────────────────────────────────────────────────
echo ""
echo "[3/3] Compiling MLSDemux ..."
make -j"$(nproc)"

echo ""
echo "================================================"
echo "  Build successful!"
echo ""
echo "  Binary location: ${BUILD_DIR}/MLSDemux"
echo ""
echo "  Quick start:"
echo "    ./run.sh -h"
echo "    ./run.sh test/test.pod5 -m WDX4_rna004_v1_0 -o result.tsv -t 16"
echo "================================================"
