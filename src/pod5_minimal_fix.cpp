// ============================================================================
// pod5_minimal_fix.cpp - 最小改动优化版
// 基于原始代码，仅优化关键瓶颈
// ============================================================================

#include "pod5.h"
#include <chrono>
#include <iostream>

class MinimalFixPod5Loader {
public:
    // 线程本地缓冲区结构 - 放在类级别以便静态成员函数访问
    struct ThreadLocalBuf {
        std::vector<float> ds_signal;
        std::vector<float> new_sig;
        std::vector<float> ada_sig;
        std::vector<float> t_scores;
        std::vector<int> cpts;
        std::vector<float> ada_seg;
    };

    // 优化版：单线程顺序读取，但避免频繁的内存分配
    static void load_ada_segs_minimal(const std::string &pod5_path,
                                      size_t start_row,
                                      size_t end_row,
                                      const int &ds_factor,
                                      const size_t &prefix_len,
                                      const int &t_num,
                                      spara *p,
                                      std::vector<std::vector<float>> &ada_segs,
                                      std::vector<std::string> &ada_seg_names) {

        ada_segs.clear();
        ada_seg_names.clear();

        if (pod5_init() != POD5_OK) {
            throw std::runtime_error("POD5 init failed");
        }

        Pod5FileReader_t *file = pod5_open_file(pod5_path.c_str());
        if (!file) {
            pod5_terminate();
            throw std::runtime_error("Failed to open POD5 file: " + pod5_path);
        }

        size_t batch_count = 0;
        if (pod5_get_read_batch_count(&batch_count, file) != POD5_OK) {
            pod5_close_and_free_reader(file);
            pod5_terminate();
            throw std::runtime_error("Failed to get batch count");
        }

        auto start_time = std::chrono::steady_clock::now();

        // 预分配大缓冲区，避免频繁malloc
        std::vector<int16_t> signal_buffer;
        signal_buffer.reserve(500000);  // 预分配500K样本

        // 线程本地存储 - 每个线程有自己的工作缓冲区（避免false sharing）
        std::vector<ThreadLocalBuf> thread_bufs(t_num);
        for (auto& buf : thread_bufs) {
            buf.ds_signal.reserve(100000);
            buf.new_sig.reserve(100000);
            buf.ada_sig.reserve(100000);
        }

        size_t global_row_idx = 0;
        size_t processed_count = 0;

        // 顺序处理每个batch - 关键点：保持顺序，但内部并行处理
        for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx) {
            if (global_row_idx >= end_row) break;

            Pod5ReadRecordBatch_t *batch = nullptr;
            if (pod5_get_read_batch(&batch, file, batch_idx) != POD5_OK || !batch) {
                continue;
            }

            size_t batch_row_count = 0;
            if (pod5_get_read_batch_row_count(&batch_row_count, batch) != POD5_OK) {
                pod5_free_read_batch(batch);
                continue;
            }

            size_t batch_start = global_row_idx;
            size_t batch_end = global_row_idx + batch_row_count;

            // 跳过不在范围内的batch
            if (batch_end <= start_row) {
                pod5_free_read_batch(batch);
                global_row_idx += batch_row_count;
                continue;
            }
            if (batch_start >= end_row) {
                pod5_free_read_batch(batch);
                break;
            }

            size_t local_start = (start_row > batch_start) ? (start_row - batch_start) : 0;
            size_t local_end = (end_row < batch_end) ? (end_row - batch_start) : batch_row_count;
            size_t rows_in_batch = local_end - local_start;

            // 预读取batch中的所有信号到内存（顺序I/O）
            struct RawSignal {
                std::vector<int16_t> signal;
                std::string read_id;
            };
            std::vector<RawSignal> batch_signals;
            batch_signals.reserve(rows_in_batch);

            for (size_t row = local_start; row < local_end; ++row) {
                ReadBatchRowInfo_t read_info;
                uint16_t version = 0;
                size_t sample_count = 0;

                if (pod5_get_read_batch_row_info_data(batch, row, READ_BATCH_ROW_INFO_VERSION,
                                                      &read_info, &version) != POD5_OK) {
                    continue;
                }

                if (pod5_get_read_complete_sample_count(file, batch, row, &sample_count) != POD5_OK) {
                    continue;
                }

                if (signal_buffer.capacity() < sample_count) {
                    signal_buffer.reserve(sample_count * 2);
                }
                signal_buffer.resize(sample_count);

                if (pod5_get_read_complete_signal(file, batch, row, sample_count,
                                                  signal_buffer.data()) != POD5_OK) {
                    continue;
                }

                RawSignal rs;
                rs.read_id = uuid_to_string(read_info.read_id);
                if (prefix_len && prefix_len < sample_count) {
                    rs.signal.assign(signal_buffer.begin(), signal_buffer.begin() + prefix_len);
                } else {
                    rs.signal = signal_buffer;
                }
                batch_signals.push_back(std::move(rs));
            }

            pod5_free_read_batch(batch);
            global_row_idx += batch_row_count;

            // 现在并行处理这个batch的信号（纯计算，无I/O）
            std::vector<std::vector<float>> local_ada_segs;
            std::vector<std::string> local_ada_names;

            #pragma omp parallel num_threads(t_num)
            {
                int tid = omp_get_thread_num();
                MinimalFixPod5Loader::ThreadLocalBuf& buf = thread_bufs[tid];
                std::vector<std::vector<float>> thread_segs;
                std::vector<std::string> thread_names;

                #pragma omp for schedule(dynamic, 10)
                for (size_t i = 0; i < batch_signals.size(); ++i) {
                    process_one_signal(batch_signals[i].signal, batch_signals[i].read_id,
                                       ds_factor, p, buf, thread_segs, thread_names);
                }

                #pragma omp critical
                {
                    local_ada_segs.insert(local_ada_segs.end(),
                                         std::make_move_iterator(thread_segs.begin()),
                                         std::make_move_iterator(thread_segs.end()));
                    local_ada_names.insert(local_ada_names.end(),
                                          thread_names.begin(),
                                          thread_names.end());
                }
            }

            ada_segs.insert(ada_segs.end(),
                           std::make_move_iterator(local_ada_segs.begin()),
                           std::make_move_iterator(local_ada_segs.end()));
            ada_seg_names.insert(ada_seg_names.end(),
                                local_ada_names.begin(),
                                local_ada_names.end());

            processed_count += batch_signals.size();

            // 进度输出
            if (batch_idx % 10 == 0) {
                auto now = std::chrono::steady_clock::now();
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - start_time).count();
                std::cerr << "\r[MinimalFix] Batch " << batch_idx << "/" << batch_count
                          << ", Processed: " << processed_count
                          << ", Segments: " << ada_segs.size()
                          << ", Elapsed: " << elapsed << "s" << std::flush;
            }
        }

        pod5_close_and_free_reader(file);
        pod5_terminate();

        auto end_time = std::chrono::steady_clock::now();
        auto total_sec = std::chrono::duration_cast<std::chrono::seconds>(end_time - start_time).count();
        std::cerr << "\n[MinimalFix] Done. Total: " << processed_count
                  << " reads, " << ada_segs.size()
                  << " segments, " << total_sec << "s" << std::endl;
    }

private:
    static void process_one_signal(const std::vector<int16_t>& local_signal,
                                   const std::string& str_read_id,
                                   int ds_factor,
                                   spara* p,
                                   MinimalFixPod5Loader::ThreadLocalBuf& buf,
                                   std::vector<std::vector<float>>& out_segs,
                                   std::vector<std::string>& out_names) {
        // 使用缓冲区避免分配
        buf.ds_signal.clear();
        downsampling(local_signal, ds_factor, buf.ds_signal);
        if (buf.ds_signal.empty()) return;

        int ada_peak_idx = find_max_idx(buf.ds_signal, p->prefix_l);
        if (ada_peak_idx < 0 || static_cast<size_t>(ada_peak_idx) >= buf.ds_signal.size()) return;

        buf.new_sig.clear();
        buf.new_sig.assign(buf.ds_signal.begin() + ada_peak_idx, buf.ds_signal.end());
        if (buf.new_sig.empty()) return;

        zscore(buf.new_sig);
        int x = find_polyA_st(buf.new_sig, p->w, p->min_polyA_l_cutoff, p->sig_v_c1, p->sig_v_c2);
        if (x <= 0) return;

        long long begin_orig = static_cast<long long>(ada_peak_idx) * ds_factor;
        long long end_orig = (static_cast<long long>(ada_peak_idx) + x) * ds_factor;

        if (begin_orig < 0 || begin_orig >= static_cast<long long>(local_signal.size())) return;
        if (end_orig > static_cast<long long>(local_signal.size())) end_orig = local_signal.size();
        if (end_orig <= begin_orig) return;

        buf.ada_sig.clear();
        for (long long k = begin_orig; k < end_orig; ++k)
            buf.ada_sig.push_back(static_cast<float>(local_signal[static_cast<size_t>(k)]));
        if (buf.ada_sig.empty()) return;

        int num = valid_cpts_w_cap_t_test(buf.ada_sig, 1, 5, p->seg_len, buf.t_scores, buf.cpts);
        if (num <= 0 || buf.cpts.empty()) return;

        std::sort(buf.cpts.begin(), buf.cpts.end());

        buf.ada_seg.clear();
        get_seg_sig(buf.ada_sig, buf.cpts, buf.ada_seg);
        if (buf.ada_seg.empty()) return;

        zscore(buf.ada_seg);

        if (buf.ada_seg.size() >= static_cast<size_t>(p->seg_len - 1)) {
            out_segs.push_back(buf.ada_seg);  // 拷贝
            out_names.push_back(str_read_id);
        }
    }
};
