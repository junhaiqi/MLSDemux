#ifndef DS_H
#define DS_H

#include <vector>
#include "utils.h"
#include <omp.h>
#include "normalize.h"

void downsampling(const std::vector<int16_t> &raw_sig, const int &ds_factor, std::vector<float> &ds_sig);

void f_downsampling(const std::vector<float> &raw_sig, const int &ds_factor, std::vector<float> &ds_sig);

inline void para_resize(std::vector< std::vector<float> > &sigs, const size_t &r_len, const int &t_num)
{
omp_set_num_threads(t_num);
#pragma omp parallel for schedule(dynamic)
  for (size_t i = 0; i < sigs.size(); ++i)
  {
    zscore(sigs[i]);
    if (sigs[i].size() > r_len)
    {
      sigs[i].resize(r_len);
    }
  }
}

#endif