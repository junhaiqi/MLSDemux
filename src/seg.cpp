#include "seg.h"
#include "utils.h"
#include "normalize.h"

void get_seg_sig(const std::vector<float> &raw_sig,
                 const std::vector<int> &cpts, std::vector<float> &seg_sig)
{
  if (cpts.size() == 0)
    return;

  size_t n_segs = cpts.size() - 1;
  seg_sig.resize(n_segs);
  for (size_t i = 0; i < n_segs; ++i)
  {
    std::vector<float> sub_sig(raw_sig.begin() + cpts[i],
                               raw_sig.begin() + cpts[i + 1]);
    float mean_value;
    mean(sub_sig, mean_value);
    seg_sig[i] = mean_value;
  }
}

void get_seg_sig_with_ori_l(const std::vector<float> &raw_sig,
                            const std::vector<int> &cpts, std::vector<float> &seg_sig)
{
  if (cpts.size() == 0)
    return;

  size_t n_segs = cpts.size() - 1;
  for (size_t i = 0; i < n_segs; ++i)
  {
    std::vector<float> sub_sig(raw_sig.begin() + cpts[i],
                               raw_sig.begin() + cpts[i + 1]);
    float mean_value;
    mean(sub_sig, mean_value);
    for (size_t j = cpts[i]; j < cpts[i + 1]; ++j)
      seg_sig.emplace_back(mean_value);
  }
}

int valid_cpts_w_cap_t_test(const std::vector<float> &raw_sig,
                            const int &min_base_obs,
                            const int &running_stat_width, const int &num_cpts,
                            std::vector<float> &t_scores,
                            std::vector<int> &cpts)
{
  assert(min_base_obs <= running_stat_width);

  int num_cands = static_cast<int>(raw_sig.size()) - 2 * running_stat_width;
  if (num_cands <= 0)
    return num_cands;

  t_scores.resize(num_cands, 0);
  for (int i = 0; i < num_cands; ++i)
  {
    std::vector<float> w1(raw_sig.begin() + i,
                          raw_sig.begin() + i + running_stat_width);
    std::vector<float> w2(raw_sig.begin() + i + running_stat_width,
                          raw_sig.begin() + i + 2 * running_stat_width);
    float m1, m2;
    mean(w1, m1);
    mean(w2, m2);
    float var1 = var(w1, m1);
    float var2 = var(w2, m2);
    if (var1 + var2 == 0)
      t_scores[i] = 0;
    else
      t_scores[i] = std::abs(m1 - m2) / std::sqrt(var1 + var2);
  }

  std::vector<int> s_idxs;
  ttest::tt_sort(t_scores, s_idxs);

  cpts.resize(num_cpts);
  cpts[0] = s_idxs[0] + running_stat_width;

  std::vector<int> cpt_blacks;
  ttest::tt_range(s_idxs[0] - min_base_obs + 1, s_idxs[0] + min_base_obs, cpt_blacks);
  std::unordered_set<int> total_blacks(cpt_blacks.begin(), cpt_blacks.end());
  total_blacks.reserve(num_cands);

  int cand_idx = 1, added_cpts = 1;
  while (added_cpts < num_cpts)
  {
    int cand_pos = s_idxs[cand_idx];
    if (total_blacks.find(cand_pos) == total_blacks.end())
    {
      cpts[added_cpts] = cand_pos + running_stat_width;
      added_cpts += 1;

      std::vector<int> cpt_blacks_new;
      ttest::tt_range(cand_pos - min_base_obs + 1, cand_pos + min_base_obs, cpt_blacks_new);
      total_blacks.insert(cpt_blacks_new.begin(), cpt_blacks_new.end());
    }
    cand_idx += 1;
    if (cand_idx >= num_cands)
    {
      cpts.resize(added_cpts);
      return added_cpts;
    }
  }
  return added_cpts;
}

void cal_tscore(const std::vector<float> &raw_sig,
                const int &running_stat_width, std::vector<float> &t_scores)
{
  int num_cands = static_cast<int>(raw_sig.size()) - 2 * running_stat_width;
  if (num_cands <= 0)
    return;

  t_scores.resize(num_cands, 0);
  for (int i = 0; i < num_cands; ++i)
  {
    std::vector<float> w1(raw_sig.begin() + i,
                          raw_sig.begin() + i + running_stat_width);
    std::vector<float> w2(raw_sig.begin() + i + running_stat_width,
                          raw_sig.begin() + i + 2 * running_stat_width);
    float m1, m2;
    mean(w1, m1);
    mean(w2, m2);
    float var1 = var(w1, m1);
    float var2 = var(w2, m2);
    if (var1 + var2 == 0)
      t_scores[i] = 0;
    else
      t_scores[i] = std::abs(m1 - m2) / std::sqrt(var1 + var2);
  }
}

void comp_sig_by_segm(const std::vector<float> &raw_sig,
                      std::vector<float> &comp_sig, const int &comp_len)
{
  std::vector<float> t_scores;
  std::vector<int> cpts;
  valid_cpts_w_cap_t_test(raw_sig, 1, 3, comp_len, t_scores, cpts);
  std::sort(cpts.begin(), cpts.end());
  get_seg_sig(raw_sig, cpts, comp_sig);
  zscore(comp_sig);
}

static int w = 3, min_polyA_l_cutoff = 30;
static float sig_v_c1 = 0.8f, sig_v_c2 = 0.35f;
static size_t prefix_l = 80;
const int seg_len = 1000;

void para_seg(const std::vector<std::vector<int16_t>> &sigs,
              const std::vector<std::vector<float>> &ds_sigs,
              std::vector<std::vector<float>> &seg_sigs,
              const int &t_num, const int &ds_factor)
{
  seg_sigs.resize(sigs.size());
  omp_set_num_threads(t_num);
#pragma omp parallel for schedule(dynamic)
  for (size_t i = 0; i < ds_sigs.size(); ++i)
  {
    std::vector<float> t_scores;
    std::vector<int> cpts;

    int ada_peak_idx = find_max_idx(ds_sigs[i], prefix_l);
    std::vector<float> new_sig(ds_sigs[i].begin() + ada_peak_idx,
                               ds_sigs[i].end());
    int x = find_polyA_st(new_sig, w, min_polyA_l_cutoff, sig_v_c1, sig_v_c2);

    if (x)
    {
      std::vector<float> ada_sig(
          sigs[i].begin() + ada_peak_idx * ds_factor,
          sigs[i].begin() + (ada_peak_idx + x) * ds_factor);
      int num = valid_cpts_w_cap_t_test(ada_sig, 1, 5, seg_len, t_scores, cpts);
      std::sort(cpts.begin(), cpts.end());
      std::vector<float> ada_seg;
      get_seg_sig(ada_sig, cpts, ada_seg);
      zscore(ada_seg);
      seg_sigs[i] = std::move(ada_seg);
    }
  }
}
