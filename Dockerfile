# MLSDemux Docker Image
# Includes CUDA runtime + pre-built Pod5/HDF5 vendored dependencies

FROM docker.1panel.live/nvidia/cuda:11.8.0-devel-ubuntu20.04

ENV DEBIAN_FRONTEND=noninteractive

# Install build tools and runtime libraries (including a newer cmake)
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        g++ \
        gcc \
        libgomp1 \
        zlib1g-dev \
        ca-certificates \
        apt-transport-https \
        gpg \
        wget \
    && wget -O - https://apt.kitware.com/keys/kitware-archive-latest.asc 2>/dev/null | gpg --dearmor - | tee /usr/share/keyrings/kitware-archive-keyring.gpg >/dev/null \
    && echo 'deb [signed-by=/usr/share/keyrings/kitware-archive-keyring.gpg] https://apt.kitware.com/ubuntu/ focal main' | tee /etc/apt/sources.list.d/kitware.list >/dev/null \
    && apt-get update \
    && apt-get install -y --no-install-recommends cmake \
    && rm -rf /var/lib/apt/lists/*

# Copy full project (source + extern + model)
WORKDIR /opt/MLSDemux
COPY . .

# Build
RUN rm -rf build && mkdir build && cd build \
    && cmake .. \
    && make -j$(nproc)

# Runtime library paths for vendored dependencies
ENV LD_LIBRARY_PATH="/opt/MLSDemux/extern/Pod5/lib:/opt/MLSDemux/extern/hdf5/build/lib:${LD_LIBRARY_PATH}"
ENV HDF5_PLUGIN_PATH="/opt/MLSDemux/extern/hdf5/build/lib"

# Default working directory for user data
WORKDIR /workspace

ENTRYPOINT ["/opt/MLSDemux/build/MLSDemux"]
