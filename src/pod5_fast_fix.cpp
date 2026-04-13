// ============================================================================
// pod5_fast_fix.cpp - 针对机械硬盘优化的快速修复版本
// ============================================================================
// 
// 使用说明：
// 1. 在你的代码中 #include "pod5_fast_fix.cpp"
// 2. 或者将本文件编译并链接到你的项目中
// 3. 用 FastPod5Loader 替换 Pod5Loader
//
// 关键优化点（针对机械硬盘）：
// - 将多线程抢锁读取改为单线程顺序读取
// - 消除随机寻道，最大化顺序I/O带宽
// - 读写分离：I/O线程和计算线程分离
//
// ============================================================================

#include "pod5.h"
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <iostream>

// 用于生产者-消费者模型的数据包
struct SignalPacket {
    std::vector<int16_t> signal;
    std::string read_id;
    bool valid = false;
};

// ============================================================================
// 快速修复版 Pod5Loader - 专为机械硬盘设计
// ============================================================================
class FastPod5Loader {
public:
    // 优化版 load_ada_segs_for_drs - 消除多线程锁竞争导致的随机寻道
    static void load_ada_segs_fast(const std::string &pod5_path,
                                   const int &ds_factor,
                                   const size_t &prefix_len,
                                   const int &t_num,
                                   spara *p,
                                   std::vector<std::vector<float>> &ada_segs,
                                   std::vector<std::string> &ada_seg_names) {
        // 默认处理所有数据（start=0, end=SIZE_MAX）
        load_ada_segs_fast_range(pod5_path, 0, SIZE_MAX, ds_factor, prefix_len,
                                 t_num, p, ada_segs, ada_seg_names);
    }

    // 优化版 load_ada_segs_range - 支持范围读取（用于批处理大文件）
    static void load_ada_segs_fast_range(const std::string &pod5_path,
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

        // ====================================================================
        // 关键优化1: 单线程顺序读取所有batch到内存
        // 这消除了多线程抢锁导致的随机寻道
        // ====================================================================
        std::cerr << "[FastLoader] Phase 1/2: Sequential reading batches (rows "
                  << start_row << " ~ " << end_row << ")..." << std::endl;

        std::vector<SignalPacket> all_packets;
        // 预估范围大小
        size_t estimated_size = std::min(end_row - start_row, batch_count * 1000);
        all_packets.reserve(estimated_size);

        std::vector<int16_t> signal_buffer;
        signal_buffer.reserve(200000); // 预分配大缓冲区

        size_t global_row_idx = 0;  // 全局行号追踪

        for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx) {
            // 提前退出条件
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

            // 检查这个batch是否在目标范围内
            size_t batch_start = global_row_idx;
            size_t batch_end = global_row_idx + batch_row_count;

            if (batch_end <= start_row) {
                // 整个batch在范围之前，跳过
                pod5_free_read_batch(batch);
                global_row_idx += batch_row_count;
                continue;
            }

            if (batch_start >= end_row) {
                // 整个batch在范围之后，结束
                pod5_free_read_batch(batch);
                break;
            }

            // 计算batch内的有效范围
            size_t local_start = (start_row > batch_start) ? (start_row - batch_start) : 0;
            size_t local_end = (end_row < batch_end) ? (end_row - batch_start) : batch_row_count;

            // 顺序读取当前batch的有效行
            for (size_t row = local_start; row < local_end; ++row) {
                ReadBatchRowInfo_t read_info;
                uint16_t version = 0;
                size_t sample_count = 0;

                if (pod5_get_read_batch_row_info_data(batch, row,
                                                      READ_BATCH_ROW_INFO_VERSION,
                                                      &read_info, &version) != POD5_OK) {
                    continue;
                }

                if (pod5_get_read_complete_sample_count(file, batch, row, &sample_count) != POD5_OK) {
                    continue;
                }

                // 重用缓冲区，避免频繁malloc
                if (signal_buffer.capacity() < sample_count) {
                    signal_buffer.reserve(sample_count * 2);
                }
                signal_buffer.resize(sample_count);

                if (pod5_get_read_complete_signal(file, batch, row, sample_count,
                                                  signal_buffer.data()) != POD5_OK) {
                    continue;
                }

                SignalPacket pkt;
                pkt.read_id = uuid_to_string(read_info.read_id);
                
                if (prefix_len && prefix_len < sample_count) {
                    pkt.signal.assign(signal_buffer.begin(), signal_buffer.begin() + prefix_len);
                } else {
                    pkt.signal = signal_buffer; // copy
                }
                pkt.valid = true;
                
                all_packets.push_back(std::move(pkt));
            }

            pod5_free_read_batch(batch);
            global_row_idx += batch_row_count;  // 更新全局行号

            if (batch_idx % 10 == 0) {
                std::cerr << "\r[FastLoader]   Batches: " << batch_idx << "/" << batch_count
                          << ", Reads: " << all_packets.size() << std::flush;
            }
        }

        pod5_close_and_free_reader(file);
        pod5_terminate();

        auto read_done = std::chrono::steady_clock::now();
        auto read_sec = std::chrono::duration_cast<std::chrono::seconds>(read_done - start_time).count();
        std::cerr << "\r[FastLoader]   Read complete: " << all_packets.size() << " reads in " 
                  << read_sec << "s" << std::endl;

        // ====================================================================
        // 关键优化2: 纯计算并行处理（无I/O竞争）
        // ====================================================================
        std::cerr << "[FastLoader] Phase 2/2: Parallel processing with " << t_num << " threads..." << std::endl;

        size_t total = all_packets.size();
        std::vector<std::vector<std::vector<float>>> thread_results(t_num);
        std::vector<std::vector<std::string>> thread_names(t_num);

        #pragma omp parallel num_threads(t_num)
        {
            int tid = omp_get_thread_num();
            
            // 线程本地缓冲区，避免false sharing
            std::vector<float> ds_signal;
            ds_signal.reserve(100000);

            #pragma omp for schedule(dynamic, 50)
            for (size_t i = 0; i < total; ++i) {
                const auto &pkt = all_packets[i];
                if (!pkt.valid) continue;

                process_single_signal(pkt.signal, pkt.read_id, ds_factor, prefix_len, p,
                                      thread_results[tid], thread_names[tid]);
            }
        }

        // 合并所有线程的结果
        size_t total_results = 0;
        for (int i = 0; i < t_num; ++i) {
            total_results += thread_results[i].size();
        }

        ada_segs.reserve(total_results);
        ada_seg_names.reserve(total_results);

        for (int i = 0; i < t_num; ++i) {
            ada_segs.insert(ada_segs.end(),
                           std::make_move_iterator(thread_results[i].begin()),
                           std::make_move_iterator(thread_results[i].end()));
            ada_seg_names.insert(ada_seg_names.end(),
                                thread_names[i].begin(),
                                thread_names[i].end());
        }

        auto done = std::chrono::steady_clock::now();
        auto proc_sec = std::chrono::duration_cast<std::chrono::seconds>(done - read_done).count();
        auto total_sec = std::chrono::duration_cast<std::chrono::seconds>(done - start_time).count();

        std::cerr << "[FastLoader]   Processing complete: " << ada_segs.size() << " segments in " 
                  << proc_sec << "s" << std::endl;
        std::cerr << "[FastLoader] Total time: " << total_sec << "s" << std::endl;
    }

private:
    // 处理单个信号的辅助函数
    static void process_single_signal(const std::vector<int16_t> &local_signal,
                                      const std::string &str_read_id,
                                      const int &ds_factor,
                                      const size_t &prefix_len,
                                      spara *p,
                                      std::vector<std::vector<float>> &out_ada_segs,
                                      std::vector<std::string> &out_ada_seg_names) {
        
        // Step 2: Downsample
        std::vector<float> ds_signal;
        downsampling(local_signal, ds_factor, ds_signal);
        if (ds_signal.empty()) return;

        // Step 3: Find adaptive peak and polyA
        int ada_peak_idx = find_max_idx(ds_signal, p->prefix_l);
        if (ada_peak_idx < 0 || static_cast<size_t>(ada_peak_idx) >= ds_signal.size()) return;

        std::vector<float> new_sig;
        {
            size_t ada_idx = static_cast<size_t>(ada_peak_idx);
            if (ada_idx < ds_signal.size()) {
                new_sig.assign(ds_signal.begin() + ada_idx, ds_signal.end());
            }
        }
        if (new_sig.empty()) return;

        zscore(new_sig);
        int x = find_polyA_st(new_sig, p->w, p->min_polyA_l_cutoff, p->sig_v_c1, p->sig_v_c2);
        if (x <= 0) return;

        long long begin_orig = static_cast<long long>(ada_peak_idx) * static_cast<long long>(ds_factor);
        long long end_orig = (static_cast<long long>(ada_peak_idx) + static_cast<long long>(x)) * static_cast<long long>(ds_factor);

        if (begin_orig < 0) return;
        if (begin_orig >= static_cast<long long>(local_signal.size())) return;
        if (end_orig > static_cast<long long>(local_signal.size())) {
            end_orig = static_cast<long long>(local_signal.size());
        }
        if (end_orig <= begin_orig) return;

        std::vector<float> ada_sig;
        ada_sig.reserve(static_cast<size_t>(end_orig - begin_orig));
        for (long long k = begin_orig; k < end_orig; ++k) {
            ada_sig.push_back(static_cast<float>(local_signal[static_cast<size_t>(k)]));
        }
        if (ada_sig.empty()) return;

        std::vector<float> t_scores;
        std::vector<int> cpts;
        int num = valid_cpts_w_cap_t_test(ada_sig, 1, 5, p->seg_len, t_scores, cpts);
        if (num <= 0 || cpts.empty()) return;

        std::sort(cpts.begin(), cpts.end());

        std::vector<float> ada_seg;
        get_seg_sig(ada_sig, cpts, ada_seg);
        if (ada_seg.empty()) return;

        zscore(ada_seg);

        if (ada_seg.size() >= static_cast<size_t>(p->seg_len - 1)) {
            out_ada_segs.emplace_back(std::move(ada_seg));
            out_ada_seg_names.emplace_back(str_read_id);
        }
    }
};

// ============================================================================
// 便捷替换宏（可选使用）
// ============================================================================

// 如果你想直接替换原有调用，取消注释下面这行：
// #define Pod5Loader::load_ada_segs_for_drs(...) FastPod5Loader::load_ada_segs_fast(__VA_ARGS__)

// 或者在你的代码中这样替换：
// 旧代码: loader.load_ada_segs_for_drs(pod5_path, ds_factor, prefix_len, t_num, p, ada_segs, ada_seg_names);
// 新代码: FastPod5Loader::load_ada_segs_fast(pod5_path, ds_factor, prefix_len, t_num, p, ada_segs, ada_seg_names);
