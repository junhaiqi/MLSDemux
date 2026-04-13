#ifndef CUDA_DEF_CUH
#define CUDA_DEF_CUH

#include <stdio.h>
#include <vector>

#define CUERR                                                                  \
  {                                                                            \
    cudaError_t err;                                                           \
    if ((err = cudaGetLastError()) != cudaSuccess) {                           \
      printf("CUDA error: %s : %s, line %d\n", cudaGetErrorString(err),        \
             __FILE__, __LINE__);                                              \
      exit(1);                                                                 \
    }                                                                          \
  }

#define STARTTIME                                                              \
  cudaEvent_t Mstart, Mstop;                                                   \
  float Mtime;                                                                 \
  cudaEventCreate(&Mstart);                                                    \
  cudaEventCreate(&Mstop);                                                     \
  cudaEventRecord(Mstart, 0);

#define STOPTIME                                                               \
  cudaEventRecord(Mstop, 0);                                                   \
  cudaEventSynchronize(Mstop);                                                 \
  cudaEventElapsedTime(&Mtime, Mstart, Mstop);                                 \
  printf("gpu time=%f sec\n", Mtime / 1000.0);

#define CLOCKSTART time_t startClock = clock();

#define CLOCKSTOP                                                              \
  time_t stopClock = clock();                                                  \
  printf("total time use=%f sec\n",                                            \
         (stopClock - startClock) / double(CLOCKS_PER_SEC));

void cudtw_dm_1024(const std::vector<std::vector<float>> &siga,
                   const std::vector<std::vector<float>> &sigb,
                   std::vector<std::vector<float>> &dm);

void cudtw_dm_1024_v3(const std::vector<std::vector<float>> &siga,
                      const std::vector<std::vector<float>> &sigb,
                      std::vector<std::vector<float>> &dm);

#ifdef __CUDACC__
__global__ void cuDTW_1024_v1(float *g_allColData, unsigned int *g_allColLength,
                              float *g_allRowData, unsigned int *g_allRowLength,
                              float *g_odata);

template <int kNumWarp = 2, int kNumPart = 32, int MaxSeqLen = 1024>
__global__ void cuDTW_warp(int num_row_data, float *g_allColData,
                           unsigned int *g_allColLength, float *g_allRowData,
                           unsigned int *g_allRowLength, float *g_odata);

template <typename DType = float, int kNumPart = 1, int kNumWarp = 1>
__global__ void cuDTW_warp_partition(DType *datas_A_ptr, unsigned int *lens_A,
                                     int num_seq_A, int datas_A_stride,
                                     DType *datas_B_ptr, unsigned int *lens_B,
                                     int num_seq_B, int datas_B_stride,
                                     DType *output_data);

template <typename DType, int kNumPart, int kNumWarp>
__global__ void cuDTW_warp_partition_multi(
    DType *datas_A_ptr, unsigned int *lens_A, int num_seq_A, int datas_A_stride,
    DType *datas_B_ptr, unsigned int *lens_B, int num_seq_B, int datas_B_stride,
    DType *output_data);
#endif

#endif
