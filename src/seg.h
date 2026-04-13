#ifndef SEG_H
#define SEG_H

#include <cmath>
#include <unordered_set>
#include <vector>
#include "detect.h"
#include <omp.h>

/**
 * @brief raw signal -> segmented signal
 * @param raw_sig raw signal
 * @param cpts change points
 * @return seg_sig
 */
void get_seg_sig(const std::vector<float> &raw_sig,
                 const std::vector<int> &cpts, std::vector<float> &seg_sig);

/**
 * @brief raw signal -> cpts (changed points), to detect the ployA signal
 * @param raw_sig raw signal, seqtagger use raw signal and wrapdemux use downsampled signal
 * @param min_base_obs a threshold for getting useful changed points (filter points with low distance)
 * @param running_stat_width winndow length, 450 or 1000 for raw signal
 * @param num_cpts the number of changed points we sampled
 * @param t_scores t-test scores
 * @return cpts changed points
 */
int valid_cpts_w_cap_t_test(const std::vector<float> &raw_sig,
                            const int &min_base_obs,
                            const int &running_stat_width, const int &num_cpts,
                            std::vector<float> &t_scores,
                            std::vector<int> &cpts);

void cal_tscore(const std::vector<float> &raw_sig, const int &running_stat_width, std::vector<float> &t_scores);

void get_seg_sig_with_ori_l(const std::vector<float> &raw_sig,
                            const std::vector<int> &cpts, std::vector<float> &seg_sig);

void comp_sig_by_segm(const std::vector<float> &raw_sig, std::vector<float> &comp_sig, const int &comp_len);

void para_seg(const std::vector<std::vector<int16_t>> &sigs, const std::vector<std::vector<float>> &ds_sigs, std::vector<std::vector<float>> &seg_sigs, const int &t_num, const int &ds_factor);

inline void clean_sigs(const std::vector<std::vector<float>> &sigs, const std::vector<std::string> &sig_names, std::vector<std::vector<float>> &cleaned_sigs, std::vector<std::string> &cleaned_sig_names)
{
    for (size_t i = 0; i < sigs.size(); ++i)
    {
        if (sigs[i].size() >= 999)
        {
            cleaned_sigs.emplace_back(sigs[i]);
            cleaned_sig_names.emplace_back(sig_names[i]);
        }
    }
}

#endif