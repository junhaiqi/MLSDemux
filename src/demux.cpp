#include "demux.h"
#include "ladder.h"
#include "utils.h"

void multi_scale_demux(
    const std::vector<std::vector<float>> &rta_segs,
    const std::vector<std::vector<float>> &bar_segs,
    const int &suffix_len,
    std::unordered_map<std::string, std::string> &dem_res,
    const std::vector<std::string> &bar_names,
    const std::vector<std::string> &rta_seg_names,
    std::unordered_map<std::string, std::string> &dem_hit_stage,
    std::unordered_map<int, int> &l1,
    std::unordered_map<int, int> &l2,
    std::unordered_map<int, int> &l3,
    const int &s1,
    const int &s2,
    const int &s3,
    const int &t_num,
    const bool &only_cpu)
{
    for (const auto &name : rta_seg_names)
        dem_hit_stage[name] = "None";

    // Precompute barcode suffix cache for all 3 scales
    std::vector<std::vector<std::vector<float>>> bar_suffix_cache(3);
    para_comp_suffix_sigs(bar_segs, s1, bar_suffix_cache[0], t_num, suffix_len);
    para_comp_suffix_sigs(bar_segs, s2, bar_suffix_cache[1], t_num, suffix_len);
    para_comp_suffix_sigs(bar_segs, s3, bar_suffix_cache[2], t_num, suffix_len);

    std::vector<std::vector<float>> dm;
    std::vector<std::vector<float>> top_vals;
    std::vector<std::vector<int>> top_indices;
    std::vector<std::string> bar_labels;

    auto run_stage = [&](const std::vector<int> &input_indices,
                         std::vector<int> &output_indices,
                         std::unordered_map<int, int> &ladder_param,
                         int scale,
                         int stage_id)
    {
        const auto &sub_bcss = bar_suffix_cache[scale];

        std::vector<std::vector<float>> sub_ext_rta_sigs;
        sub_ext_rta_sigs.reserve(input_indices.size());
        for (int idx : input_indices)
            sub_ext_rta_sigs.emplace_back(rta_segs[idx]);

        const int comp_len = (scale == 0 ? s1 : (scale == 1 ? s2 : s3));
        para_comp_suffix_sigs(sub_ext_rta_sigs, comp_len, sub_ext_rta_sigs,
                              t_num, suffix_len);

        if (!only_cpu)
            cudtw_dm_1024_v3(sub_bcss, sub_ext_rta_sigs, dm);
        else
            para_cal_dtw_dm(sub_bcss, sub_ext_rta_sigs, t_num, dm);

        get_col_topN_min_with_indices(dm, t_num, top_vals, top_indices);

        bar_labels.assign(top_indices.size(), "None");
        ladder(ladder_param, bar_labels, top_indices, bar_names);

        output_indices.clear();
        for (size_t i = 0; i < bar_labels.size(); ++i)
        {
            int orig_idx = input_indices[i];
            if (bar_labels[i] != "None")
            {
                dem_res[rta_seg_names[orig_idx]] = bar_labels[i];
                dem_hit_stage[rta_seg_names[orig_idx]] = std::to_string(stage_id);
            }
            else
            {
                output_indices.push_back(orig_idx);
            }
        }

        top_indices.clear();
        top_vals.clear();
    };

    std::vector<int> idx_stage1(rta_segs.size());
    std::iota(idx_stage1.begin(), idx_stage1.end(), 0);

    std::vector<int> idx_stage2;
    run_stage(idx_stage1, idx_stage2, l1, 0, 1);

    std::vector<int> idx_stage3;
    run_stage(idx_stage2, idx_stage3, l2, 1, 2);

    std::vector<int> idx_final;
    run_stage(idx_stage3, idx_final, l3, 2, 3);

    for (int idx : idx_final)
        dem_res[rta_seg_names[idx]] = "None";
}

void para_comp_suffix_sigs(const std::vector<std::vector<float>> &bar_segs,
                           const int &comp_len,
                           std::vector<std::vector<float>> &sub_bcss,
                           const int &t_num,
                           const int &suffix_len)
{
    sub_bcss.resize(bar_segs.size());
    omp_set_num_threads(t_num);
#pragma omp parallel for schedule(dynamic)
    for (size_t i = 0; i < bar_segs.size(); ++i)
    {
        std::vector<float> tmp(bar_segs[i].end() - suffix_len, bar_segs[i].end());
        std::vector<float> comp_sig;
        comp_sig_by_segm(tmp, comp_sig, comp_len);
        sub_bcss[i] = std::move(comp_sig);
    }
}

void load_raw_sigs(const std::string &fn,
                   std::vector<std::vector<int16_t>> &raw_sigs,
                   const size_t &max_obs_trace,
                   std::vector<std::string> &raw_sig_ids)
{
    int x = detect_file_format(fn);

    if (x == 2) // pod5
    {
        auto item = Pod5Loader(fn);
        item.load_all();

        auto &signals = item.signals();
        auto &ids = item.read_ids();

        raw_sigs.reserve(raw_sigs.size() + signals.size());
        raw_sig_ids.reserve(raw_sig_ids.size() + ids.size());

        for (size_t i = 0; i < signals.size(); ++i)
        {
            if (signals[i].size() > max_obs_trace)
            {
                signals[i].resize(max_obs_trace);
                signals[i].shrink_to_fit();
            }
            raw_sigs.push_back(std::move(signals[i]));
            raw_sig_ids.push_back(std::move(ids[i]));
        }
    }
    else
    {
        std::cerr << "Warning: " << fn << " Open Error (not a fast5/pod5 file)!\n";
        exit(-1);
    }
}

void ds_raw_sigs(const std::vector<std::vector<int16_t>> &raw_sigs,
                 int ds_factor, int t_num,
                 std::vector<std::vector<float>> &ds_sigs)
{
    if (ds_factor <= 0)
        throw std::invalid_argument("Downsampling factor must be > 0");

    ds_sigs.resize(raw_sigs.size());
    omp_set_num_threads(t_num);
#pragma omp parallel for schedule(dynamic)
    for (size_t i = 0; i < raw_sigs.size(); ++i)
        downsampling(raw_sigs[i], ds_factor, ds_sigs[i]);
}

void get_col_min_and_second_min_with_index(
    const std::vector<std::vector<float>> &matrix, const int &t_num,
    std::vector<float> &min_vals, std::vector<float> &second_min_vals,
    std::vector<int> &min_indices)
{
    if (matrix.empty() || matrix[0].empty())
        return;

    int n = matrix.size();
    int m = matrix[0].size();

    min_vals.assign(m, std::numeric_limits<float>::max());
    second_min_vals.assign(m, std::numeric_limits<float>::max());
    min_indices.assign(m, -1);

    omp_set_num_threads(t_num);
#pragma omp parallel for schedule(dynamic)
    for (int col = 0; col < m; ++col)
    {
        float min_val = std::numeric_limits<float>::max();
        float second_min_val = std::numeric_limits<float>::max();
        int min_idx = -1;

        for (int row = 0; row < n; ++row)
        {
            float val = matrix[row][col];
            if (val < min_val)
            {
                second_min_val = min_val;
                min_val = val;
                min_idx = row;
            }
            else if (val < second_min_val && val != min_val)
            {
                second_min_val = val;
            }
        }

        min_vals[col] = min_val;
        second_min_vals[col] = second_min_val;
        min_indices[col] = min_idx;
    }
}

static const int TOP_N = 150;

void get_col_topN_min_with_indices(
    const std::vector<std::vector<float>> &matrix, const int &t_num,
    std::vector<std::vector<float>> &top_vals,
    std::vector<std::vector<int>> &top_indices)
{
    if (matrix.empty() || matrix[0].empty())
        return;

    int n = matrix.size();
    int m = matrix[0].size();

    top_vals.resize(m);
    top_indices.resize(m);

    omp_set_num_threads(t_num);
#pragma omp parallel for schedule(dynamic)
    for (int col = 0; col < m; ++col)
    {
        std::vector<std::pair<float, int>> col_vals;
        col_vals.reserve(n);
        for (int row = 0; row < n; ++row)
            col_vals.emplace_back(matrix[row][col], row);

        int k = std::min(TOP_N, n);
        std::partial_sort(col_vals.begin(), col_vals.begin() + k, col_vals.end());

        top_vals[col].resize(k);
        top_indices[col].resize(k);
        for (int i = 0; i < k; ++i)
        {
            top_vals[col][i] = col_vals[i].first;
            top_indices[col][i] = col_vals[i].second;
        }
    }
}

void get_mode_bc_label(const std::vector<std::vector<int>> &top_indices,
                       const std::vector<std::string> &bc_names,
                       std::vector<std::string> &bar_labels)
{
    bar_labels.assign(top_indices.size(), "None");

    const int bar_num = 4;
    std::unordered_map<int, int> l1, l2, l3, l4, l5;
    get_ladder(bar_num, 3,   l1);
    get_ladder(bar_num, 2.8, l2);
    get_ladder(bar_num, 2.6, l3);
    get_ladder(bar_num, 2.4, l4);
    get_ladder(bar_num, 2.2, l5);

    ladder(l1, bar_labels, top_indices, bc_names);
    ladder(l2, bar_labels, top_indices, bc_names);
    ladder(l3, bar_labels, top_indices, bc_names);
    ladder(l4, bar_labels, top_indices, bc_names);
    ladder(l5, bar_labels, top_indices, bc_names);
}
