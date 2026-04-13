#ifndef NORM_H
#define NORM_H

#include <vector>
#include <numeric>
#include <cmath>
#include <algorithm>

void zscore(std::vector<float> &signal, float *avg = nullptr, float *stdev = nullptr);

inline float median(std::vector<float> &v)
{
    size_t n = v.size();
    std::sort(v.begin(), v.end());
    if (n % 2 == 0)
        return (v[n / 2 - 1] + v[n / 2]) / 2.0;
    else
        return v[n / 2];
}

void robust_zscore(std::vector<float> &signal, float *med = nullptr);

#endif // !NORM_H