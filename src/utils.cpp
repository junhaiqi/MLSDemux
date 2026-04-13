#include "utils.h"

void print_rss(const std::string &tag) {
    std::ifstream statm("/proc/self/statm");
    if (!statm.is_open()) return;

    size_t size, resident;
    statm >> size >> resident;

    long page_size_kb = sysconf(_SC_PAGESIZE) / 1024; // KB
    double rss_mb = resident * page_size_kb / 1024.0; // MB

    std::cout << "[MEM][" << tag << "] RSS = " << rss_mb << " MB\n";
}

void mean(const std::vector<float> &data, float &mean_value)
{
  float sum = std::accumulate(data.begin(), data.end(), 0.0);
  mean_value = sum / data.size();
}

float var(const std::vector<float> &data, const float &mean_value)
{
  float var_value = 0;
  for (size_t i = 0; i < data.size(); ++i)
  {
    float diff = data[i] - mean_value;
    var_value += diff * diff;
  }
  return var_value;
}

void ttest::tt_sort(const std::vector<float> &tscores,
                    std::vector<int> &s_idxs)
{
  s_idxs.resize(tscores.size());
  std::iota(s_idxs.begin(), s_idxs.end(), 0);
  std::sort(s_idxs.begin(), s_idxs.end(),
            [&tscores](int a, int b)
            { return tscores[a] > tscores[b]; });
}
