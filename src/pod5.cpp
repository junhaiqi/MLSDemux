#include "pod5.h"
// #include "pod5_format/c_api.h"
#include <stdexcept>
#include <string>
#include <vector>

Pod5Loader::Pod5Loader(const std::string &pod5_path) : pod5_path_(pod5_path)
{
  if (pod5_init() != POD5_OK)
  {
    throw std::runtime_error("POD5 init failed");
  }
}

void Pod5Loader::load_all(size_t prefix)
{
  signals_.clear();
  read_ids_.clear();
  Pod5FileReader_t *file = pod5_open_file(pod5_path_.c_str());
  if (!file)
  {
    throw std::runtime_error("Failed to open POD5 file: " + pod5_path_);
  }

  size_t batch_count = 0;
  if (pod5_get_read_batch_count(&batch_count, file) != POD5_OK)
  {
    pod5_close_and_free_reader(file);
    pod5_terminate();
    throw std::runtime_error("Failed to get batch count");
  }

  signals_.reserve(batch_count * 1000);
  read_ids_.reserve(batch_count * 1000);
  std::vector<int16_t> signal_buffer;

  for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx)
  {
    Pod5ReadRecordBatch_t *batch = nullptr;
    if (pod5_get_read_batch(&batch, file, batch_idx) != POD5_OK || !batch)
    {
      continue;
    }

    size_t batch_row_count = 0;
    if (pod5_get_read_batch_row_count(&batch_row_count, batch) != POD5_OK)
    {
      pod5_free_read_batch(batch);
      continue;
    }

    for (size_t row = 0; row < batch_row_count; ++row)
    {
      ReadBatchRowInfo_t read_info;
      uint16_t version = 0;
      if (pod5_get_read_batch_row_info_data(batch, row,
                                            READ_BATCH_ROW_INFO_VERSION,
                                            &read_info, &version) != POD5_OK)
      {
        continue;
      }

      std::string str_read_id = uuid_to_string(read_info.read_id);
      read_ids_.push_back(str_read_id);

      size_t sample_count = 0;
      if (pod5_get_read_complete_sample_count(file, batch, row,
                                              &sample_count) != POD5_OK)
      {
        continue;
      }

      signal_buffer.resize(sample_count);
      if (pod5_get_read_complete_signal(file, batch, row, sample_count,
                                        signal_buffer.data()) != POD5_OK)
      {
        continue;
      }

      if (!prefix)
      {
        signals_.push_back(signal_buffer);
      }
      else
      {
        if (prefix > signal_buffer.size())
        {
          signal_buffer.resize(prefix);
        }
        signals_.push_back(signal_buffer);
      }
    }

    pod5_free_read_batch(batch);
  }

  pod5_close_and_free_reader(file);
  pod5_terminate();

  if (signals_.size() != read_ids_.size())
  {
    throw std::runtime_error("Data loading inconsistency detected");
  }
}

void Pod5Loader::load_ada_segs_for_drs(const std::string &pod5_path,
                                       const int &ds_factor,
                                       const size_t &prefix_len,
                                       const int &t_num,
                                       spara *p,
                                       std::vector<std::vector<float>> &ada_segs,
                                       std::vector<std::string> &ada_seg_names)
{
  // clear previous data
  signals_.clear();
  read_ids_.clear();

  // sp_opt_init(p);

  // open pod5 file (use the function parameter pod5_path)
  Pod5FileReader_t *file = pod5_open_file(pod5_path.c_str());
  if (!file)
  {
    throw std::runtime_error("Failed to open POD5 file: " + pod5_path);
  }

  size_t batch_count = 0;
  if (pod5_get_read_batch_count(&batch_count, file) != POD5_OK)
  {
    pod5_close_and_free_reader(file);
    pod5_terminate();
    throw std::runtime_error("Failed to get batch count");
  }

  // Reserve some capacity heuristically (optional)
  ada_segs.clear();
  ada_seg_names.clear();

  // Temporary buffers will be thread-local inside parallel region
  for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx)
  {
    Pod5ReadRecordBatch_t *batch = nullptr;
    if (pod5_get_read_batch(&batch, file, batch_idx) != POD5_OK || !batch)
    {
      continue;
    }

    size_t batch_row_count = 0;
    if (pod5_get_read_batch_row_count(&batch_row_count, batch) != POD5_OK)
    {
      pod5_free_read_batch(batch);
      continue;
    }

// Parallelize processing rows in this batch.
// NOTE: pod5 read calls are executed inside a critical section to be safe.
#pragma omp parallel num_threads(t_num)
    {
      // Thread-local outputs to avoid concurrent push_back on shared vectors.
      std::vector<std::vector<float>> local_ada_segs;
      std::vector<std::string> local_ada_seg_names;
      std::vector<std::string> local_read_ids; // store read ids encountered in this thread

// Per-iteration local buffers will be allocated inside loop
#pragma omp for schedule(dynamic)
      for (size_t row = 0; row < batch_row_count; ++row)
      {
        // Step 1: Read metadata + signal from pod5
        ReadBatchRowInfo_t read_info;
        uint16_t version = 0;
        size_t sample_count = 0;

        // We serialize pod5 API calls because many C libraries are not thread-safe
        // when reading from the same file handle. Keep the critical section minimal.
        std::vector<int16_t> local_signal;
#pragma omp critical(pod5_read)
        {
          if (pod5_get_read_batch_row_info_data(batch, row,
                                                READ_BATCH_ROW_INFO_VERSION,
                                                &read_info, &version) == POD5_OK &&
              pod5_get_read_complete_sample_count(file, batch, row, &sample_count) == POD5_OK &&
              sample_count > 0)
          {
            local_signal.resize(sample_count);
            if (pod5_get_read_complete_signal(file, batch, row, sample_count,
                                              local_signal.data()) != POD5_OK)
              local_signal.clear();
          }
        }

        if (local_signal.empty())
          continue;

        // Convert read id to string (this should be thread-safe if uuid_to_string is reentrant)
        std::string str_read_id = uuid_to_string(read_info.read_id);
        local_read_ids.emplace_back(str_read_id);

        // Optionally trim by prefix length
        if (prefix_len && prefix_len < local_signal.size())
        {
          local_signal.resize(prefix_len);
        }

        // Step 2: Downsample the signal (operate on local_signal -> produce ds_signal)
        std::vector<float> ds_signal;
        downsampling(local_signal, ds_factor, ds_signal);

        if (ds_signal.empty())
          continue;

        // Step 3: find adaptive peak and polyA
        int ada_peak_idx = find_max_idx(ds_signal, p->prefix_l);
        if (ada_peak_idx < 0 || static_cast<size_t>(ada_peak_idx) >= ds_signal.size())
          continue;

        // create new_sig from ds_signal suffix; check bounds
        std::vector<float> new_sig;
        {
          size_t ada_idx = static_cast<size_t>(ada_peak_idx);
          if (ada_idx < ds_signal.size())
            new_sig.assign(ds_signal.begin() + ada_idx, ds_signal.end());
        }

        if (new_sig.empty())
          continue;

        zscore(new_sig);
        int x = find_polyA_st(new_sig, p->w, p->min_polyA_l_cutoff, p->sig_v_c1, p->sig_v_c2);
        if (x <= 0)
          continue;

        // compute original-signal indices and clamp to available length
        long long begin_orig = static_cast<long long>(ada_peak_idx) * static_cast<long long>(ds_factor);
        long long end_orig = (static_cast<long long>(ada_peak_idx) + static_cast<long long>(x)) * static_cast<long long>(ds_factor);

        if (begin_orig < 0)
          continue;
        if (begin_orig >= static_cast<long long>(local_signal.size()))
          continue;

        if (end_orig > static_cast<long long>(local_signal.size()))
          end_orig = static_cast<long long>(local_signal.size());

        if (end_orig <= begin_orig)
          continue;

        // Build ada_sig (float) from original int16 signal (safe bounds)
        std::vector<float> ada_sig;
        ada_sig.reserve(static_cast<size_t>(end_orig - begin_orig));
        for (long long k = begin_orig; k < end_orig; ++k)
        {
          ada_sig.push_back(static_cast<float>(local_signal[static_cast<size_t>(k)]));
        }

        if (ada_sig.empty())
          continue;

        // Step 4: detect change points and build segment
        std::vector<float> t_scores;
        std::vector<int> cpts;
        int num = valid_cpts_w_cap_t_test(ada_sig, 1, 5, p->seg_len, t_scores, cpts);
        if (num <= 0 || cpts.empty())
          continue;

        std::sort(cpts.begin(), cpts.end());

        std::vector<float> ada_seg;
        get_seg_sig(ada_sig, cpts, ada_seg);
        if (ada_seg.empty())
          continue;

        // normalize
        zscore(ada_seg);

        // push to thread-local output lists
        // std::cerr << p->seg_len << "\t" << ada_seg.size() << "\n";
        if (ada_seg.size() >= p->seg_len - 1)
        {
          // std::cerr << "***\n";
          local_ada_segs.emplace_back(std::move(ada_seg));
          local_ada_seg_names.emplace_back(str_read_id);
        }
      } // end for rows

// Merge thread-local outputs into global containers in one critical section
#pragma omp critical(merge_outputs)
      {
        // merge read ids
        if (!local_read_ids.empty())
        {
          read_ids_.insert(read_ids_.end(), local_read_ids.begin(), local_read_ids.end());
        }
        if (!local_ada_segs.empty())
        {
          ada_segs.insert(ada_segs.end(),
                          std::make_move_iterator(local_ada_segs.begin()),
                          std::make_move_iterator(local_ada_segs.end()));
        }
        if (!local_ada_seg_names.empty())
        {
          ada_seg_names.insert(ada_seg_names.end(),
                               local_ada_seg_names.begin(), local_ada_seg_names.end());
        }
      }
    } // end omp parallel

    pod5_free_read_batch(batch);
  } // end batches

  pod5_close_and_free_reader(file);
  pod5_terminate();

  // Note: signals_ is intentionally unused here (we only collected ada_segs / ada_seg_names).
  // Remove the previous inconsistency check that compared signals_.size() with read_ids_.size().
}

void Pod5Loader::load_ada_segs_range(const std::string &pod5_path,
                                     size_t start_row,
                                     size_t end_row,
                                     const int &ds_factor,
                                     const size_t &prefix_len,
                                     const int &t_num,
                                     spara *p,
                                     std::vector<std::vector<float>> &ada_segs,
                                     std::vector<std::string> &ada_seg_names)
{
    ada_segs.clear();
    ada_seg_names.clear();
    read_ids_.clear();

    if (pod5_init() != POD5_OK)
    {
      throw std::runtime_error("POD5 init failed");
    }
    Pod5FileReader_t *file = pod5_open_file(pod5_path.c_str());
    if (!file)
        throw std::runtime_error("Failed to open POD5 file: " + pod5_path);

    size_t batch_count = 0;
    if (pod5_get_read_batch_count(&batch_count, file) != POD5_OK)
    {
        pod5_close_and_free_reader(file);
        pod5_terminate();
        throw std::runtime_error("Failed to get batch count");
    }

    size_t global_row_idx = 0;

    for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx)
    {
        Pod5ReadRecordBatch_t *batch = nullptr;
        if (pod5_get_read_batch(&batch, file, batch_idx) != POD5_OK || !batch)
            continue;

        size_t batch_row_count = 0;
        if (pod5_get_read_batch_row_count(&batch_row_count, batch) != POD5_OK)
        {
            pod5_free_read_batch(batch);
            continue;
        }

#pragma omp parallel num_threads(t_num)
        {
            std::vector<std::vector<float>> local_ada_segs;
            std::vector<std::string> local_ada_seg_names;
            std::vector<std::string> local_read_ids;

#pragma omp for schedule(dynamic)
            for (size_t row = 0; row < batch_row_count; ++row)
            {
                size_t row_global = global_row_idx + row;

                if (row_global < start_row) continue;
                if (row_global >= end_row) continue; // stop after end_row

                ReadBatchRowInfo_t read_info;
                uint16_t version = 0;
                size_t sample_count = 0;
                std::vector<int16_t> local_signal;

#pragma omp critical(pod5_read)
                {
                    if (pod5_get_read_batch_row_info_data(batch, row, READ_BATCH_ROW_INFO_VERSION,
                                                          &read_info, &version) == POD5_OK &&
                        pod5_get_read_complete_sample_count(file, batch, row, &sample_count) == POD5_OK &&
                        sample_count > 0)
                    {
                        local_signal.resize(sample_count);
                        if (pod5_get_read_complete_signal(file, batch, row, sample_count,
                                                          local_signal.data()) != POD5_OK)
                            local_signal.clear();
                    }
                }
                if (local_signal.empty()) continue;

                std::string str_read_id = uuid_to_string(read_info.read_id);
                local_read_ids.push_back(str_read_id);

                if (prefix_len && prefix_len < local_signal.size())
                    local_signal.resize(prefix_len);

                std::vector<float> ds_signal;
                downsampling(local_signal, ds_factor, ds_signal);

                if (ds_signal.empty()) continue;

                int ada_peak_idx = find_max_idx(ds_signal, p->prefix_l);
                if (ada_peak_idx < 0 || static_cast<size_t>(ada_peak_idx) >= ds_signal.size())
                    continue;

                std::vector<float> new_sig(ds_signal.begin() + ada_peak_idx, ds_signal.end());
                if (new_sig.empty()) continue;

                zscore(new_sig);
                int polyA_len = find_polyA_st(new_sig, p->w, p->min_polyA_l_cutoff,
                                              p->sig_v_c1, p->sig_v_c2);
                if (polyA_len <= 0) continue;

                long long begin_orig = static_cast<long long>(ada_peak_idx) * ds_factor;
                long long end_orig = (static_cast<long long>(ada_peak_idx) + polyA_len) * ds_factor;
                if (begin_orig < 0 || begin_orig >= static_cast<long long>(local_signal.size()))
                    continue;
                if (end_orig > static_cast<long long>(local_signal.size()))
                    end_orig = static_cast<long long>(local_signal.size());
                if (end_orig <= begin_orig)
                    continue;

                std::vector<float> ada_seg;
                ada_seg.reserve(static_cast<size_t>(end_orig - begin_orig));
                for (long long k = begin_orig; k < end_orig; ++k)
                    ada_seg.push_back(static_cast<float>(local_signal[k]));

                if (ada_seg.empty()) continue;

                std::vector<float> t_scores;
                std::vector<int> cpts;
                int num = valid_cpts_w_cap_t_test(ada_seg, 1, 5, p->seg_len, t_scores, cpts);
                if (num <= 0 || cpts.empty()) continue;

                std::sort(cpts.begin(), cpts.end());
                std::vector<float> final_seg;
                get_seg_sig(ada_seg, cpts, final_seg);
                if (final_seg.empty()) continue;

                zscore(final_seg);

                if (final_seg.size() >= p->seg_len - 1)
                {
                    local_ada_segs.emplace_back(std::move(final_seg));
                    local_ada_seg_names.emplace_back(str_read_id);
                }
            } // end for row

#pragma omp critical(merge_outputs)
            {
                if (!local_ada_segs.empty())
                {
                    ada_segs.insert(ada_segs.end(),
                                    std::make_move_iterator(local_ada_segs.begin()),
                                    std::make_move_iterator(local_ada_segs.end()));
                    ada_seg_names.insert(ada_seg_names.end(),
                                         local_ada_seg_names.begin(),
                                         local_ada_seg_names.end());
                    read_ids_.insert(read_ids_.end(), local_read_ids.begin(), local_read_ids.end());

                    local_ada_segs.clear();
                    local_ada_seg_names.clear();
                    local_read_ids.clear();
                }
            }

        } // end omp parallel

        pod5_free_read_batch(batch);
        global_row_idx += batch_row_count;
        if (global_row_idx >= end_row) break; 
    }

    pod5_close_and_free_reader(file);
    pod5_terminate();
}