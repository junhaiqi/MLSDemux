#!/bin/bash
# Build the MLSDemux Docker image on an internet-connected machine and save it as a .tar file.
#
# Usage:
#   chmod +x docker_build_and_save.sh
#   ./docker_build_and_save.sh [tag] [output_tar]
#
# Example:
#   ./docker_build_and_save.sh mlsdemux:latest ./mlsdemux-image.tar

set -e

TAG="${1:-mlsdemux:latest}"
OUTPUT="${2:-./mlsdemux-image.tar}"

echo "==> Building Docker image: ${TAG}"
docker build -t "${TAG}" .

echo "==> Saving image to: ${OUTPUT}"
docker save "${TAG}" -o "${OUTPUT}"

echo "==> Done. Image size:"
ls -lh "${OUTPUT}"

echo ""
echo "To transfer and load on another server:"
echo "  scp ${OUTPUT} user@target-server:/path/"
echo "  ssh user@target-server 'docker load -i /path/$(basename ${OUTPUT})'"
