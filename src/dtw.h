#ifndef DTW_H
#define DTW_H

#include <vector>
#include <cmath>
#include <omp.h>
#include <algorithm>
#include <limits>
#include <utility>

float dtw(const std::vector<float> &seq1, const std::vector<float> &seq2);

float norm_dtw(const std::vector<float> &seq1, const std::vector<float> &seq2);

void para_cal_dtw_dm(const std::vector<std::vector<float>> &siga,
                     const std::vector<std::vector<float>> &sigb,
                     const int &t_num,
                     std::vector<std::vector<float>> &dist_matrix);


#endif // !DTW_H
