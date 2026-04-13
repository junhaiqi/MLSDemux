#ifndef UTILS_H
#define UTILS_H
#include <algorithm>
#include <cassert>
#include <iostream>
#include <numeric>
#include <vector>
#include <chrono>
#include <iomanip>

#include <fstream>
#include <unistd.h>

void mean(const std::vector<float> &data, float &mean_value);
float var(const std::vector<float> &data, const float &mean_value);

void print_rss(const std::string &tag);

inline int find_max_idx(const std::vector<float> &sig, size_t &prefix_l)
{
  prefix_l = prefix_l <= sig.size() ? prefix_l : sig.size();
  auto max_iter = std::max_element(sig.begin(), sig.begin() + prefix_l);
  return std::distance(sig.begin(), max_iter);
}

namespace ttest
{
  void tt_sort(const std::vector<float> &tscores, std::vector<int> &s_idxs);

  inline void tt_range(const int &left, const int &right, std::vector<int> &res)
  {
    assert(left <= right);
    int size_ = right - left;
    res.resize(size_);
    for (int i = 0; i < size_; ++i)
      res[i] = i + left;
  }

  inline void max_tscore(const std::vector<float> &tscores, float &max_score,
                         int &max_idx)
  {

    auto max_it = std::max_element(tscores.begin(), tscores.end());
    max_score = *max_it;
    max_idx = std::distance(tscores.begin(),
                            max_it); // NOTE: need to add the winndow length to
                                     // get true max changed point
  }

  inline void find_expect_cpt(const std::vector<float> &tscores, const int &w,
                              const int &c1, const int &c2, int &e_cpt)
  {
    std::vector<int> s_idxs;
    ttest::tt_sort(tscores, s_idxs);
    for (size_t i = 0; i < s_idxs.size(); ++i)
    {
      if (s_idxs[i] > c1 && s_idxs[i] < c2)
      {
        e_cpt = s_idxs[i] + w;
        break;
      }
    }
  }
} // namespace ttest

inline void print_min_sig_len(std::vector<std::vector<float>> &sigs)
{
  size_t min_len = 1000000;
  for (size_t i = 0; i < sigs.size(); ++i)
  {
    // std::cerr << sigs[i].size() << "\n";
    if (sigs[i].size() < min_len)
    {
      min_len = sigs[i].size();
    }
  }
  std::cerr << min_len << "\n";
}

inline void our_free_2vec_sigs(std::vector<std::vector<int16_t>> &vec)
{
  for (auto &row : vec)
  {
    std::vector<int16_t>().swap(row);
  }
  std::vector<std::vector<int16_t>>().swap(vec);
}

inline void our_free_2vec_dm(std::vector<std::vector<float>> &vec)
{
  for (auto &row : vec)
  {
    std::vector<float>().swap(row);
  }
  std::vector<std::vector<float>>().swap(vec);
}

inline void log(const std::string &message, const std::string &level = "INFO")
{
  auto now = std::chrono::system_clock::now();
  auto time_t = std::chrono::system_clock::to_time_t(now);

  std::cerr << "[" << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S") << "] "
            // << "[" << std::setw(5) << level << "] "
            << "[" << level << "] "
            << message << std::endl;
}

#endif