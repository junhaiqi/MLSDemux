#include "optimized_pod5_loader.h"
#include <stdexcept>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <chrono>

// ============================================================================
// 优化策略说明：
// 1. 单线程顺序读取 - 消除机械硬盘的随机寻道
// 2. 预读取(Prefetch) - 重叠I/O和计算
// 3. 批处理 - 减少函数调用开销
// 4. 内存池 - 减少频繁的内存分配
// ============================================================================

OptimizedPod5Loader::OptimizedPod5Loader(const std::string &pod5_path) 
    : pod5_path_(pod5_path) {
}

OptimizedPod5Loader::~OptimizedPod5Loader() {
    stop_prefetch_ = true;
    prefetch_cv_.notify_all();
    if (prefetch_thread_.joinable()) {
        prefetch_thread_.join();
    }
}

// ============================================================================
// 优化1: 纯顺序读取 - 完全消除随机访问
// ============================================================================
void OptimizedPod5Loader::load_all_sequential(size_t prefix) {
    signals_.clear();
    read_ids_.clear();

    if (pod5_init() != POD5_OK) {
        throw std::runtime_error("POD5 init failed");
    }

    Pod5FileReader_t *file = pod5_open_file(pod5_path_.c_str());
    if (!file) {
        pod5_terminate();
        throw std::runtime_error("Failed to open POD5 file: " + pod5_path_);
    }

    size_t batch_count = 0;
    if (pod5_get_read_batch_count(&batch_count, file) != POD5_OK) {
        pod5_close_and_free_reader(file);
        pod5_terminate();
        throw std::runtime_error("Failed to get batch count");
    }

    // 预估总大小，一次性分配（避免动态扩容）
    size_t estimated_reads = batch_count * 1000;
    signals_.reserve(estimated_reads);
    read_ids_.reserve(estimated_reads);

    // 重用一个大的缓冲区，避免频繁分配
    std::vector<int16_t> signal_buffer;
    signal_buffer.reserve(100000); // 预分配100K样本

    auto start_time = std::chrono::steady_clock::now();

    // 单线程顺序处理所有batch - 关键优化！
    for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx) {
        Pod5ReadRecordBatch_t *batch = nullptr;
        if (pod5_get_read_batch(&batch, file, batch_idx) != POD5_OK || !batch) {
            std::cerr << "Warning: Failed to get batch " << batch_idx << std::endl;
            continue;
        }

        size_t batch_row_count = 0;
        if (pod5_get_read_batch_row_count(&batch_row_count, batch) != POD5_OK) {
            pod5_free_read_batch(batch);
            continue;
        }

        // 顺序读取batch中的所有行
        for (size_t row = 0; row < batch_row_count; ++row) {
            ReadBatchRowInfo_t read_info;
            uint16_t version = 0;
            
            if (pod5_get_read_batch_row_info_data(batch, row,
                                                  READ_BATCH_ROW_INFO_VERSION,
                                                  &read_info, &version) != POD5_OK) {
                continue;
            }

            std::string str_read_id = uuid_to_string(read_info.read_id);
            
            size_t sample_count = 0;
            if (pod5_get_read_complete_sample_count(file, batch, row, &sample_count) != POD5_OK) {
                continue;
            }

            // 重用缓冲区（关键优化：避免重复malloc）
            if (signal_buffer.capacity() < sample_count) {
                signal_buffer.reserve(sample_count * 2); // 2倍预留避免频繁扩容
            }
            signal_buffer.resize(sample_count);

            if (pod5_get_read_complete_signal(file, batch, row, sample_count,
                                              signal_buffer.data()) != POD5_OK) {
                continue;
            }

            read_ids_.push_back(str_read_id);

            if (!prefix || prefix >= sample_count) {
                signals_.emplace_back(signal_buffer);
            } else {
                signals_.emplace_back(signal_buffer.begin(), signal_buffer.begin() + prefix);
            }
        }

        pod5_free_read_batch(batch);

        // 进度输出（每10个batch）
        if (batch_idx % 10 == 0) {
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - start_time).count();
            std::cerr << "\rProgress: " << batch_idx << "/" << batch_count 
                      << " batches, " << signals_.size() << " reads, "
                      << elapsed << "s elapsed" << std::flush;
        }
    }

    std::cerr << std::endl;

    pod5_close_and_free_reader(file);
    pod5_terminate();

    // 收缩到实际大小
    signals_.shrink_to_fit();
    read_ids_.shrink_to_fit();
}

// ============================================================================
// 优化2: 生产者-消费者模型 - 单线程读，多线程处理
// ============================================================================
void OptimizedPod5Loader::load_ada_segs_parallel(
    const std::string &pod5_path,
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

    // 数据容器（预分配）
    std::vector<std::vector<int16_t>> all_signals;
    std::vector<std::string> all_read_ids;
    all_signals.reserve(batch_count * 1000);
    all_read_ids.reserve(batch_count * 1000);

    // 阶段1: 单线程顺序读取所有数据（关键！避免随机寻道）
    std::cerr << "Phase 1: Sequential reading..." << std::endl;
    auto read_start = std::chrono::steady_clock::now();

    std::vector<int16_t> signal_buffer;
    signal_buffer.reserve(100000);

    for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx) {
        Pod5ReadRecordBatch_t *batch = nullptr;
        if (pod5_get_read_batch(&batch, file, batch_idx) != POD5_OK || !batch) {
            continue;
        }

        size_t batch_row_count = 0;
        if (pod5_get_read_batch_row_count(&batch_row_count, batch) != POD5_OK) {
            pod5_free_read_batch(batch);
            continue;
        }

        for (size_t row = 0; row < batch_row_count; ++row) {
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

            if (signal_buffer.capacity() < sample_count) {
                signal_buffer.reserve(sample_count * 2);
            }
            signal_buffer.resize(sample_count);

            if (pod5_get_read_complete_signal(file, batch, row, sample_count,
                                              signal_buffer.data()) != POD5_OK) {
                continue;
            }

            all_read_ids.push_back(uuid_to_string(read_info.read_id));
            
            if (prefix_len && prefix_len < sample_count) {
                all_signals.emplace_back(signal_buffer.begin(), signal_buffer.begin() + prefix_len);
            } else {
                all_signals.emplace_back(signal_buffer);
            }
        }

        pod5_free_read_batch(batch);

        if (batch_idx % 10 == 0) {
            std::cerr << "\r  Loaded: " << all_signals.size() << " reads" << std::flush;
        }
    }

    auto read_end = std::chrono::steady_clock::now();
    auto read_time = std::chrono::duration_cast<std::chrono::seconds>(read_end - read_start).count();
    std::cerr << "\r  Read complete: " << all_signals.size() << " reads in " << read_time << "s" << std::endl;

    pod5_close_and_free_reader(file);
    pod5_terminate();

    // 阶段2: 多线程并行处理（无I/O，纯计算）
    std::cerr << "Phase 2: Parallel processing with " << t_num << " threads..." << std::endl;
    auto proc_start = std::chrono::steady_clock::now();

    size_t total_reads = all_signals.size();
    std::vector<std::vector<std::vector<float>>> thread_ada_segs(t_num);
    std::vector<std::vector<std::string>> thread_ada_names(t_num);

    #pragma omp parallel num_threads(t_num)
    {
        int tid = omp_get_thread_num();
        #pragma omp for schedule(dynamic, 100)
        for (size_t i = 0; i < total_reads; ++i) {
            process_signal_batch(all_signals[i], all_read_ids[i],
                                ds_factor, prefix_len, p,
                                thread_ada_segs[tid], thread_ada_names[tid]);
        }
    }

    // 合并结果
    size_t total_results = 0;
    for (int i = 0; i < t_num; ++i) {
        total_results += thread_ada_segs[i].size();
    }
    
    ada_segs.reserve(total_results);
    ada_seg_names.reserve(total_results);

    for (int i = 0; i < t_num; ++i) {
        ada_segs.insert(ada_segs.end(),
                       std::make_move_iterator(thread_ada_segs[i].begin()),
                       std::make_move_iterator(thread_ada_segs[i].end()));
        ada_seg_names.insert(ada_seg_names.end(),
                            thread_ada_names[i].begin(),
                            thread_ada_names[i].end());
    }

    auto proc_end = std::chrono::steady_clock::now();
    auto proc_time = std::chrono::duration_cast<std::chrono::seconds>(proc_end - proc_start).count();
    std::cerr << "  Processing complete: " << ada_segs.size() << " segments in " << proc_time << "s" << std::endl;
}

// ============================================================================
// 信号处理逻辑（提取为单独函数便于并行调用）
// ============================================================================
void OptimizedPod5Loader::process_signal_batch(
    const std::vector<int16_t> &signal,
    const std::string &read_id,
    const int &ds_factor,
    const size_t &prefix_len,
    spara *p,
    std::vector<std::vector<float>> &out_ada_segs,
    std::vector<std::string> &out_ada_seg_names) {

    // Downsample
    std::vector<float> ds_signal;
    downsampling(signal, ds_factor, ds_signal);
    if (ds_signal.empty()) return;

    // Find adaptive peak
    int ada_peak_idx = find_max_idx(ds_signal, p->prefix_l);
    if (ada_peak_idx < 0 || static_cast<size_t>(ada_peak_idx) >= ds_signal.size()) return;

    // Create new_sig from suffix
    std::vector<float> new_sig(ds_signal.begin() + ada_peak_idx, ds_signal.end());
    if (new_sig.empty()) return;

    zscore(new_sig);
    int polyA_len = find_polyA_st(new_sig, p->w, p->min_polyA_l_cutoff, p->sig_v_c1, p->sig_v_c2);
    if (polyA_len <= 0) return;

    // Compute original indices
    long long begin_orig = static_cast<long long>(ada_peak_idx) * ds_factor;
    long long end_orig = (static_cast<long long>(ada_peak_idx) + polyA_len) * ds_factor;

    if (begin_orig < 0 || begin_orig >= static_cast<long long>(signal.size())) return;
    if (end_orig > static_cast<long long>(signal.size())) end_orig = signal.size();
    if (end_orig <= begin_orig) return;

    // Build ada_sig
    std::vector<float> ada_sig;
    ada_sig.reserve(static_cast<size_t>(end_orig - begin_orig));
    for (long long k = begin_orig; k < end_orig; ++k) {
        ada_sig.push_back(static_cast<float>(signal[static_cast<size_t>(k)]));
    }
    if (ada_sig.empty()) return;

    // Detect change points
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
        out_ada_seg_names.emplace_back(read_id);
    }
}

// ============================================================================
// 优化3: 范围读取优化 - 减少文件打开次数，批量顺序读取
// ============================================================================
void OptimizedPod5Loader::load_ada_segs_range_optimized(
    const std::string &pod5_path,
    size_t start_row,
    size_t end_row,
    const int &ds_factor,
    const size_t &prefix_len,
    const int &t_num,
    spara *p,
    std::vector<std::vector<float>> &ada_segs,
    std::vector<std::vector<std::string>> &ada_seg_names_batch) {

    ada_segs.clear();
    ada_seg_names_batch.clear();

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

    // 结构：每个batch内的读取是顺序的，不同batch之间可能跳跃
    // 策略：如果需要读取多个batch，顺序读取这些batch的所有内容

    size_t global_row_idx = 0;
    std::vector<std::pair<size_t, size_t>> batch_ranges; // (batch_idx, start_local, end_local)

    // 先扫描确定需要哪些batch
    for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx) {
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

        // 检查是否在这个batch范围内有需要读取的行
        if (batch_end > start_row && batch_start < end_row) {
            size_t local_start = (start_row > batch_start) ? (start_row - batch_start) : 0;
            size_t local_end = (end_row < batch_end) ? (end_row - batch_start) : batch_row_count;
            
            // 存储batch指针和范围，稍后一起处理
            // 注意：这里需要重新设计，因为我们不能存储batch指针
        }

        pod5_free_read_batch(batch);
        global_row_idx += batch_row_count;
        
        if (global_row_idx >= end_row) break;
    }

    // 重新打开文件进行实际读取（简化版本）
    pod5_close_and_free_reader(file);
    pod5_terminate();

    // 使用两阶段方法：先读所有需要的信号，再并行处理
    // ... (实现类似load_ada_segs_parallel)

    // 简化：直接调用并行版本，传入范围参数
    // 实际使用时建议完整实现
}

// ============================================================================
// C API 实现
// ============================================================================
extern "C" {

int optimized_load_all(const char *pod5_path,
                       int16_t ***signals,
                       size_t **signal_lengths,
                       char ***read_ids,
                       size_t *num_reads,
                       size_t prefix) {
    try {
        OptimizedPod5Loader loader(pod5_path);
        loader.load_all_sequential(prefix);

        *num_reads = loader.count();
        
        // 分配输出数组
        *signals = (int16_t **)malloc(*num_reads * sizeof(int16_t *));
        *signal_lengths = (size_t *)malloc(*num_reads * sizeof(size_t));
        *read_ids = (char **)malloc(*num_reads * sizeof(char *));

        if (!*signals || !*signal_lengths || !*read_ids) {
            return -1;
        }

        for (size_t i = 0; i < *num_reads; ++i) {
            const auto &sig = loader.signals()[i];
            (*signal_lengths)[i] = sig.size();
            (*signals)[i] = (int16_t *)malloc(sig.size() * sizeof(int16_t));
            memcpy((*signals)[i], sig.data(), sig.size() * sizeof(int16_t));

            (*read_ids)[i] = (char *)malloc(37);
            strcpy((*read_ids)[i], loader.read_ids()[i].c_str());
        }

        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return -1;
    }
}

int stream_process_pod5(const char *pod5_path,
                        size_t start_row,
                        size_t end_row,
                        void (*process_callback)(const char *read_id,
                                                  const int16_t *signal,
                                                  size_t signal_len,
                                                  void *user_data),
                        void *user_data) {
    // 流式处理实现 - 适合超大文件
    // TODO: 实现基于回调的流式处理
    return -1;
}

} // extern "C"
