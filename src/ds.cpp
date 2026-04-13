#include "ds.h"

void downsampling(const std::vector<int16_t> &raw_sig, const int &ds_factor,
                  std::vector<float> &ds_sig)
{
  size_t n = raw_sig.size();
  int ds_size = n / ds_factor;
  ds_sig.resize(ds_size);
  size_t c = 0;
  for (size_t i = 0; i + ds_factor < n; i += ds_factor)
  {
    float sum = 0;
    for (int j = 0; j < ds_factor; ++j)
    {
      sum += raw_sig[i + j];
    }
    ds_sig[c] = sum / ds_factor;
    ++c;
  }
}

void f_downsampling(const std::vector<float> &raw_sig, const int &ds_factor,
                    std::vector<float> &ds_sig)
{
  size_t n = raw_sig.size();
  int ds_size = n / ds_factor;
  ds_sig.resize(ds_size);
  size_t c = 0;
  for (size_t i = 0; i + ds_factor < n; i += ds_factor)
  {
    float sum = 0;
    for (int j = 0; j < ds_factor; ++j)
    {
      sum += raw_sig[i + j];
    }
    ds_sig[c] = sum / ds_factor;
    ++c;
  }
}