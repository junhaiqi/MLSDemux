#include "normalize.h"

void zscore(std::vector<float> &signal, float *avg, float *stdev)
{
  float sum = std::accumulate(signal.begin(), signal.end(), 0.0);
  float mean = sum / signal.size();

  float acc = 0.0;
  for (size_t i = signal.size(); i--;)
  {
    signal[i] = signal[i] - mean;
    acc += signal[i] * signal[i];
  }

  float deviation = std::sqrt(acc / signal.size());

  for (size_t i = signal.size(); i--;)
  {
    signal[i] /= deviation;
  }

  if (avg)
  {
    *avg = mean;
  }
  if (stdev)
  {
    *stdev = deviation;
  }
}

void robust_zscore(std::vector<float> &signal, float *med)
{
  float med_val = median(signal);
  size_t n = signal.size();
  std::vector<float> abs_diff(n);

  for (size_t i = 0; i < n; ++i)
  {
    abs_diff[i] = std::abs(signal[i] - med_val);
  }

  float mad = median(abs_diff);
  if (mad == 0.0f)
    mad = 1e-6f;

  mad *= 1.4826f;
  for (size_t i = 0; i < n; ++i)
  {
    signal[i] = (signal[i] - med_val) / mad;
  }

  if (med)
  {
    *med = med_val;
  }
}