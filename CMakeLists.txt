cmake_minimum_required(VERSION 3.18)
project(MLSDemux LANGUAGES CXX CUDA)

set(HDF5_ROOT "${PROJECT_SOURCE_DIR}/extern/hdf5/build")
set(HDF5_INCLUDE_DIR "${HDF5_ROOT}/include")
set(HDF5_LIB_DIR "${HDF5_ROOT}/lib")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_BUILD_TYPE Release)

set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -funroll-loops")
set(CMAKE_CUDA_FLAGS_RELEASE
    "${CMAKE_CUDA_FLAGS_RELEASE} -O3 -lineinfo --use_fast_math -Xptxas -O3,-v"
)

find_package(Threads REQUIRED)
find_package(CUDAToolkit REQUIRED)
find_package(OpenMP REQUIRED)

if(OpenMP_CXX_FOUND)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${OpenMP_CXX_FLAGS}")
endif()

if(EXISTS "${PROJECT_SOURCE_DIR}/extern/Pod5/lib/libpod5_format.so")
    message(STATUS "Found Pod5 library: ${PROJECT_SOURCE_DIR}/extern/Pod5/lib/libpod5_format.so")
else()
    message(FATAL_ERROR "Pod5 library not found at: ${PROJECT_SOURCE_DIR}/extern/Pod5/lib/libpod5_format.so")
endif()

include_directories(${PROJECT_SOURCE_DIR}/extern/Pod5/include)

# ── main executable ────────────────────────────────────────────────────────────
add_executable(MLSDemux
    src/main.cpp
    src/pod5.cpp
    src/pod5_fast_fix.cpp
    src/pod5_fast_fix_v2.cpp
    src/pod5_auto_detect.cpp
    src/pod5_minimal_fix.cpp
    src/optimized_pod5_loader.cpp
    src/pod5_streaming_loader.cpp
    src/seg.cpp
    src/utils.cpp
    src/ds.cpp
    src/dtw.cpp
    src/normalize.cpp
    src/cmd.cpp
    src/demux.cpp
    src/detect.cpp
    src/cuda_dummy.cu
)

set_target_properties(MLSDemux PROPERTIES CUDA_SEPARABLE_COMPILATION ON)

target_include_directories(MLSDemux PRIVATE
    ${HDF5_INCLUDE_DIR}
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/extern/Pod5/include
)

target_link_directories(MLSDemux PRIVATE
    ${HDF5_LIB_DIR}
    ${PROJECT_SOURCE_DIR}/extern/Pod5/lib
)

target_compile_features(MLSDemux PRIVATE cxx_std_17)

target_link_libraries(MLSDemux
    ${PROJECT_SOURCE_DIR}/lib/libcudtw.a
    OpenMP::OpenMP_CXX
    CUDA::cudart
    pod5_format
    ${HDF5_LIB_DIR}/libhdf5.a
    ${HDF5_LIB_DIR}/libvbz_hdf_plugin.so
    Threads::Threads
    z dl m
)