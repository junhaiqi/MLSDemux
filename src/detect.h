#ifndef DETECT_H
#define DETECT_H

#include "utils.h"
#include <vector>
#include <cmath>
#include <algorithm>

//
inline bool check_rta_cpt(const std::vector<float> &ds_sig, const int &cpt,
                          const int &min_ploya_sig_len, const float &cutoff)
{

  if (cpt + min_ploya_sig_len + 10 > ds_sig.size())
  {
    return false;
  }

  std::vector<float> sub_sig(ds_sig.begin() + cpt + 20,
                             ds_sig.begin() + cpt + 20 + min_ploya_sig_len);
  float m_v;
  mean(sub_sig, m_v);
  if (var(sub_sig, m_v) / sub_sig.size() < cutoff)
  {
    return true;
  }
  return false;
}

inline int find_best_cpt(const std::vector<float> &ds_sig,
                         std::vector<int> &cpts, const int &min_ploya_sig_len,
                         const float &cutoff, const int &min_rta_pos,
                         const int &max_rta_pos)
{

  for (const int &cpt : cpts)
  {
    if (cpt < min_rta_pos || cpt > max_rta_pos)
    {
      continue;
    }
    if (check_rta_cpt(ds_sig, cpt, min_ploya_sig_len, cutoff))
    {
      return cpt;
    }
  }

  return 1;
}

inline void find_diff(const std::vector<float> &sig, const size_t &w, std::vector<float> &diff_v)
{
  const size_t n = sig.size();
  if (n == 0 || w == 0 || n <= w)
  {
    diff_v.clear();
  }

  const size_t output_size = n - w;
  diff_v.resize(output_size);

  for (size_t i = w; i < n; ++i)
  {
    float max_diff = 0.0f;
    for (size_t j = 1; j <= w; ++j)
    {
      max_diff = std::max(std::abs(sig[i] - sig[i - j]), max_diff);
      // max_diff = std::min(std::abs(sig[i] - sig[i - j]), max_diff);
    }
    diff_v[i - w] = max_diff;
  }
}

inline int remove_polya_tail(const std::vector<float> &diff_v, int min_len = 10, float cutoff1 = 0.5, float cutoff2 = 1.2)
{
  int tail_len = 0;
  int last_idx = static_cast<int>(diff_v.size()) - 1;
  if (last_idx < 0)
    return 0;

  for (int i = last_idx; i >= 0; --i)
  {
    if (diff_v[i] < cutoff1)
    {
      tail_len++;
    }
    else if (diff_v[i] > cutoff2)
    {
      if (tail_len >= min_len)
      {
        return i;
      }
      else
        return 0;
    }
    else
    {
      return last_idx;
    }
  }

  return 0;
}

inline int find_polyA_st(const std::vector<float> &sig, const int &w, const int &polyA_len_cutoff, const float &sig_value_cutoff1, const float &sig_value_cutoff2, int min_st_cutoff = 100)
{
  if (sig.size() < min_st_cutoff + w + 1 )
  {
    return 0;
  }

  std::vector<float> diff_lst;
  for (size_t i = 0; i < sig.size() - w - 1; ++i)
  {
    float diff = 0.0;
    for (size_t j = i + 1; j <= i + w; ++j)
    {
      diff = std::max(diff, std::fabs(sig[j] - sig[i]));
    }
    diff_lst.push_back(diff);
  }

  int polyA_st = 0;
  int end = 0;

  for (size_t i = min_st_cutoff; i < diff_lst.size(); ++i)
  {
    int _len = 1;
    if (i < end)
      continue;

    if (diff_lst[i] < sig_value_cutoff2)
    {
      for (size_t j = i + 1; j < diff_lst.size(); ++j)
      {
        if (diff_lst[j] < sig_value_cutoff2)
        {
          _len += 1;
          end = j;
        }
        else
        {
          break;
        }
      }
    }

    if (_len >= polyA_len_cutoff && sig[i] > 0) // polyA signal value is strong
    {
      polyA_st = static_cast<int>(i);
      break; // Only find the first region
    }
  }

  for (int i = polyA_st; i >= min_st_cutoff; --i)
  {
    if (diff_lst[i] > sig_value_cutoff1)
    {
      return i;
    }
  }

  return 0;
}

#endif