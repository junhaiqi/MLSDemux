#ifndef OPTIMIZED_POD5_LOADER_H
#define OPTIMIZED_POD5_LOADER_H

#include <stdint.h>
#include <string>
#include <vector>
#include <memory>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <atomic>
#include "pod5.h"
#include "seg.h"
#include "ds.h"

// 预读取缓冲区结构
struct PrefetchBuffer {
    std::vector<std::vector<int16_t>> signals;
    std::vector<std::string> read_ids;
    size_t batch_idx;
    bool valid = false;
};

// 优化的Pod5Loader - 专为机械硬盘顺序读取优化
class OptimizedPod5Loader {
public:
    explicit OptimizedPod5Loader(const std::string &pod5_path);
    ~OptimizedPod5Loader();

    // 顺序读取所有数据（优化版）- 单线程读，消除随机寻道
    void load_all_sequential(size_t prefix = 0);

    // 并行处理版 - 生产者-消费者模型，一个线程读，多个线程处理
    void load_ada_segs_parallel(const std::string &pod5_path,
                                const int &ds_factor,
                                const size_t &prefix_len,
                                const int &t_num,
                                spara *p,
                                std::vector<std::vector<float>> &ada_segs,
                                std::vector<std::string> &ada_seg_names);

    // 范围读取优化版
    void load_ada_segs_range_optimized(const std::string &pod5_path,
                                       size_t start_row,
                                       size_t end_row,
                                       const int &ds_factor,
                                       const size_t &prefix_len,
                                       const int &t_num,
                                       spara *p,
                                       std::vector<std::vector<float>> &ada_segs,
                                       std::vector<std::vector<std::string>> &ada_seg_names_batch);

    // 内存映射式批量读取（如果pod5库支持）
    void load_batches_memory_efficient(size_t max_memory_mb = 1024);

    std::vector<std::vector<int16_t>> &signals() { return signals_; }
    const std::vector<std::string> &read_ids() const { return read_ids_; }
    size_t count() const { return read_ids_.size(); }

private:
    std::vector<std::vector<int16_t>> signals_;
    std::vector<std::string> read_ids_;
    std::string pod5_path_;

    // 预读取相关
    std::atomic<bool> stop_prefetch_{false};
    std::thread prefetch_thread_;
    std::mutex prefetch_mutex_;
    std::condition_variable prefetch_cv_;
    std::queue<std::unique_ptr<PrefetchBuffer>> prefetch_queue_;
    static constexpr size_t MAX_PREFETCH_QUEUE = 2; // 限制内存使用

    // 内部辅助函数
    void prefetch_worker(Pod5FileReader_t *file, size_t batch_count);
    void process_signal_batch(const std::vector<int16_t> &signal,
                              const std::string &read_id,
                              const int &ds_factor,
                              const size_t &prefix_len,
                              spara *p,
                              std::vector<std::vector<float>> &out_ada_segs,
                              std::vector<std::string> &out_ada_seg_names);
};

// C风格API便于集成
extern "C" {
    // 快速顺序读取（推荐用于机械硬盘）
    int optimized_load_all(const char *pod5_path,
                           int16_t ***signals,
                           size_t **signal_lengths,
                           char ***read_ids,
                           size_t *num_reads,
                           size_t prefix);

    // 流式处理 - 处理大文件而不全部载入内存
    int stream_process_pod5(const char *pod5_path,
                            size_t start_row,
                            size_t end_row,
                            void (*process_callback)(const char *read_id,
                                                      const int16_t *signal,
                                                      size_t signal_len,
                                                      void *user_data),
                            void *user_data);
}

#endif // OPTIMIZED_POD5_LOADER_H
