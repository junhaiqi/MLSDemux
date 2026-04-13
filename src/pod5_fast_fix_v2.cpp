// ============================================================================
// pod5_fast_fix_v2.cpp - 改进的全内存缓冲版（解决线程利用率问题）
// ============================================================================

#include "pod5.h"
#include <atomic>
#include <chrono>
#include <iostream>
#include <iomanip>

class FastPod5LoaderV2 {
public:
    static void load_ada_segs_fast_v2(const std::string &pod5_path,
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

        // ============================================================================
        // 阶段1: 单线程顺序读取（最大化磁盘带宽）
        // ============================================================================
        std::cerr << "[FastV2] Phase 1/2: Reading all data..." << std::endl;

        struct SignalPacket {
            std::vector<int16_t> signal;
            std::string read_id;
        };

        std::vector<SignalPacket> all_packets;
        all_packets.reserve(100000);  // 预估

        std::vector<int16_t> signal_buffer;
        signal_buffer.reserve(500000);

        size_t global_row_idx = 0;

        for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx) {
            if (global_row_idx >= end_row) break;

            Pod5ReadRecordBatch_t *batch = nullptr;
            if (pod5_get_read_batch(&batch, file, batch_idx) != POD5_OK || !batch) continue;

            size_t batch_row_count = 0;
            if (pod5_get_read_batch_row_count(&batch_row_count, batch) != POD5_OK) {
                pod5_free_read_batch(batch);
                continue;
            }

            size_t batch_start = global_row_idx;
            size_t batch_end = global_row_idx + batch_row_count;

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

            for (size_t row = local_start; row < local_end; ++row) {
                ReadBatchRowInfo_t read_info;
                uint16_t version = 0;
                size_t sample_count = 0;

                if (pod5_get_read_batch_row_info_data(batch, row, READ_BATCH_ROW_INFO_VERSION,
                                                      &read_info, &version) != POD5_OK) continue;
                if (pod5_get_read_complete_sample_count(file, batch, row, &sample_count) != POD5_OK) continue;

                if (signal_buffer.capacity() < sample_count) signal_buffer.reserve(sample_count * 2);
                signal_buffer.resize(sample_count);

                if (pod5_get_read_complete_signal(file, batch, row, sample_count,
                                                  signal_buffer.data()) != POD5_OK) continue;

                SignalPacket pkt;
                pkt.read_id = uuid_to_string(read_info.read_id);
                if (prefix_len && prefix_len < sample_count) {
                    pkt.signal.assign(signal_buffer.begin(), signal_buffer.begin() + prefix_len);
                } else {
                    pkt.signal = signal_buffer;
                }
                all_packets.push_back(std::move(pkt));
            }

            pod5_free_read_batch(batch);
            global_row_idx += batch_row_count;

            if (batch_idx % 10 == 0) {
                std::cerr << "\r[FastV2]   Read: " << all_packets.size() << " signals" << std::flush;
            }
        }

        pod5_close_and_free_reader(file);
        pod5_terminate();

        auto read_done = std::chrono::steady_clock::now();
        auto read_sec = std::chrono::duration_cast<std::chrono::seconds>(read_done - start_time).count();
        std::cerr << "\r[FastV2]   Read complete: " << all_packets.size() << " signals in " << read_sec << "s" << std::endl;

        // ============================================================================
        // 阶段2: 并行处理（使用动态调度确保所有线程忙碌）
        // ============================================================================
        std::cerr << "[FastV2] Phase 2/2: Processing with " << t_num << " threads..." << std::endl;

        size_t total = all_packets.size();
        
        // 使用原子计数器动态分配任务，确保负载均衡
        std::atomic<size_t> next_idx{0};
        std::atomic<size_t> processed_count{0};
        std::atomic<size_t> seg_count{0};

        // 线程结果预分配
        std::vector<std::vector<std::vector<float>>> thread_results(t_num);
        std::vector<std::vector<std::string>> thread_names(t_num);

        #pragma omp parallel num_threads(t_num)
        {
            int tid = omp_get_thread_num();
            
            // 线程本地缓冲区
            ThreadLocalBuf buf;
            buf.ds_signal.reserve(100000);
            buf.new_sig.reserve(100000);
            buf.ada_sig.reserve(100000);

            std::vector<std::vector<float>> local_segs;
            std::vector<std::string> local_names;
            local_segs.reserve(1000);  // 预分配避免动态扩容
            local_names.reserve(1000);

            // 动态任务分配：每个线程从原子计数器获取下一个任务
            while (true) {
                size_t idx = next_idx.fetch_add(1);
                if (idx >= total) break;

                const auto& pkt = all_packets[idx];
                
                process_one_signal(pkt.signal, pkt.read_id, ds_factor, p, buf,
                                  local_segs, local_names);

                size_t proc = ++processed_count;
                if (proc % 1000 == 0) {
                    #pragma omp critical
                    {
                        std::cerr << "\r[FastV2]   Processed: " << proc << "/" << total 
                                  << " (" << (proc * 100 / total) << "%)" << std::flush;
                    }
                }
            }

            // 保存线程结果
            thread_results[tid] = std::move(local_segs);
            thread_names[tid] = std::move(local_names);
            seg_count += thread_results[tid].size();
        }

        // 合并结果
        for (int i = 0; i < t_num; ++i) {
            ada_segs.insert(ada_segs.end(),
                           std::make_move_iterator(thread_results[i].begin()),
                           std::make_move_iterator(thread_results[i].end()));
            ada_seg_names.insert(ada_seg_names.end(),
                                thread_names[i].begin(),
                                thread_names[i].end());
        }

        auto total_end = std::chrono::steady_clock::now();
        auto proc_sec = std::chrono::duration_cast<std::chrono::seconds>(total_end - read_done).count();
        auto total_sec = std::chrono::duration_cast<std::chrono::seconds>(total_end - start_time).count();

        std::cerr << "\n[FastV2] Processing: " << proc_sec << "s, Total: " << total_sec << "s" << std::endl;
        std::cerr << "[FastV2] Segments: " << ada_segs.size() << std::endl;
    }

private:
    struct ThreadLocalBuf {
        std::vector<float> ds_signal;
        std::vector<float> new_sig;
        std::vector<float> ada_sig;
        std::vector<float> t_scores;
        std::vector<int> cpts;
        std::vector<float> ada_seg;
    };

    static void process_one_signal(const std::vector<int16_t>& local_signal,
                                   const std::string& str_read_id,
                                   int ds_factor,
                                   spara* p,
                                   ThreadLocalBuf& buf,
                                   std::vector<std::vector<float>>& out_segs,
                                   std::vector<std::string>& out_names) {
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
            out_segs.push_back(buf.ada_seg);
            out_names.push_back(str_read_id);
        }
    }
};
