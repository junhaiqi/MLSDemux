#ifndef DEMUX_H
#define DEMUX_H

#include "cudtw.cuh"
#include "ds.h"
#include "fp.h"
#include "normalize.h"
#include "pod5.h"
#include "seg.h"
#include "dtw.h"
#include <iostream>
#include <omp.h>
#include <vector>
#include <unordered_map>

typedef struct
{
  std::vector<float> exd_bar_sig;
  std::string id;
  std::string bar_label;
  bool dmx_succ = true;
  std::string fail_rept;
  float best_dtw_d;
  float s_best_dtw_d;
  float confidence;
} drs_t;

void load_raw_sigs(const std::string &fn,
                   std::vector<std::vector<int16_t>> &raw_sigs,
                   const size_t &max_obs_trace,
                   std::vector<std::string> &raw_sig_ids);

void ds_raw_sigs(const std::vector<std::vector<int16_t>> &raw_sigs,
                 int ds_factor, int t_num,
                 std::vector<std::vector<float>> &ds_sigs);

void get_col_min_and_second_min_with_index(
    const std::vector<std::vector<float>> &matrix, const int &t_num,
    std::vector<float> &min_vals, std::vector<float> &second_min_vals,
    std::vector<int> &min_indices);

void get_col_topN_min_with_indices(
    const std::vector<std::vector<float>> &matrix, const int &t_num,
    std::vector<std::vector<float>> &top_vals,
    std::vector<std::vector<int>> &top_indices);

inline std::string decode_bc(const std::string &s)
{
  size_t dash_pos = s.find('-');
  if (dash_pos != std::string::npos)
    return s.substr(0, dash_pos);
  return "-1";
}

void get_mode_bc_label(const std::vector<std::vector<int>> &top_indices,
                       const std::vector<std::string> &bc_names,
                       std::vector<std::string> &bar_labels);

void multi_scale_demux(const std::vector<std::vector<float>> &rta_segs,
                       const std::vector<std::vector<float>> &bar_segs,
                       const int &suffix_len,
                       std::unordered_map<std::string, std::string> &dem_res,
                       const std::vector<std::string> &bar_names,
                       const std::vector<std::string> &rta_seg_names,
                       std::unordered_map<std::string, std::string> &dem_hit_stage,
                       std::unordered_map<int, int> &l1,
                       std::unordered_map<int, int> &l2,
                       std::unordered_map<int, int> &l3,
                       const int &s1, const int &s2, const int &s3,
                       const int &t_num, const bool &only_cpu);

void para_comp_suffix_sigs(const std::vector<std::vector<float>> &bar_segs,
                           const int &comp_len,
                           std::vector<std::vector<float>> &sub_bcss,
                           const int &t_num,
                           const int &suffix_len);

#endif
