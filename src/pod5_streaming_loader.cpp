// ============================================================================
// pod5_streaming_loader.cpp - 真正的流式生产者-消费者优化
// ============================================================================

#include "pod5.h"
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>

static constexpr size_t QUEUE_CAPACITY = 500;

struct StreamingPacket {
    std::vector<int16_t> signal;
    std::string read_id;
    bool valid = false;
    bool is_eof = false;
};

template<typename T>
class BoundedQueue {
public:
    BoundedQueue(size_t capacity) : capacity_(capacity) {}

    void push(T item) {
        std::unique_lock<std::mutex> lock(mutex_);
        not_full_.wait(lock, [this] { return queue_.size() < capacity_ || stop_; });
        if (stop_) return;
        queue_.push(std::move(item));
        not_empty_.notify_one();
    }

    bool pop(T& item) {
        std::unique_lock<std::mutex> lock(mutex_);
        not_empty_.wait(lock, [this] { return !queue_.empty() || stop_; });
        if (queue_.empty()) return false;
        item = std::move(queue_.front());
        queue_.pop();
        not_full_.notify_one();
        return true;
    }

    void stop() {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
        not_empty_.notify_all();
        not_full_.notify_all();
    }

private:
    std::queue<T> queue_;
    mutable std::mutex mutex_;
    std::condition_variable not_empty_;
    std::condition_variable not_full_;
    size_t capacity_;
    bool stop_ = false;
};

class StreamingPod5Loader {
public:
    static void load_ada_segs_streaming(const std::string &pod5_path,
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

        auto total_start = std::chrono::steady_clock::now();
        BoundedQueue<StreamingPacket> packet_queue(QUEUE_CAPACITY);
        std::atomic<size_t> total_read{0};
        std::atomic<size_t> total_processed{0};
        std::atomic<bool> reader_done{false};

        // 生产者线程
        std::thread reader_thread(reader_worker,
                                  std::ref(pod5_path),
                                  start_row, end_row, prefix_len,
                                  t_num,  // 传递线程数
                                  std::ref(packet_queue),
                                  std::ref(total_read));

        // 消费者线程
        std::vector<std::thread> processor_threads;
        std::vector<std::vector<std::vector<float>>> thread_results(t_num);
        std::vector<std::vector<std::string>> thread_names(t_num);

        for (int i = 0; i < t_num; ++i) {
            processor_threads.emplace_back(processor_worker,
                                           i,
                                           std::ref(packet_queue),
                                           ds_factor, prefix_len, p,
                                           std::ref(thread_results[i]),
                                           std::ref(thread_names[i]),
                                           std::ref(total_processed));
        }

        // 监控线程
        std::thread monitor_thread(monitor_worker,
                                   std::ref(total_read),
                                   std::ref(total_processed),
                                   std::ref(reader_done));

        reader_thread.join();
        reader_done = true;
        for (auto& t : processor_threads) t.join();
        monitor_thread.join();

        // 合并结果
        for (int i = 0; i < t_num; ++i) {
            ada_segs.insert(ada_segs.end(),
                           std::make_move_iterator(thread_results[i].begin()),
                           std::make_move_iterator(thread_results[i].end()));
            ada_seg_names.insert(ada_seg_names.end(),
                                thread_names[i].begin(),
                                thread_names[i].end());
        }

        auto total_sec = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - total_start).count();
        std::cerr << "\n[StreamingLoader] Total reads: " << total_read.load()
                  << ", segments: " << ada_segs.size() << ", time: " << total_sec << "s\n";
    }

private:
    static void reader_worker(const std::string &pod5_path,
                              size_t start_row, size_t end_row, size_t prefix_len,
                              int t_num,  // 接收线程数
                              BoundedQueue<StreamingPacket> &queue,
                              std::atomic<size_t> &total_read) {
        if (pod5_init() != POD5_OK) { queue.stop(); return; }
        Pod5FileReader_t *file = pod5_open_file(pod5_path.c_str());
        if (!file) { pod5_terminate(); queue.stop(); return; }

        size_t batch_count = 0;
        if (pod5_get_read_batch_count(&batch_count, file) != POD5_OK) {
            pod5_close_and_free_reader(file);
            pod5_terminate();
            queue.stop();
            return;
        }

        std::vector<int16_t> signal_buffer;
        signal_buffer.reserve(200000);
        size_t global_row_idx = 0;

        for (size_t batch_idx = 0; batch_idx < batch_count && global_row_idx < end_row; ++batch_idx) {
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

                StreamingPacket pkt;
                pkt.read_id = uuid_to_string(read_info.read_id);
                if (prefix_len && prefix_len < sample_count) {
                    pkt.signal.assign(signal_buffer.begin(), signal_buffer.begin() + prefix_len);
                } else {
                    pkt.signal = signal_buffer;
                }
                pkt.valid = true;
                queue.push(std::move(pkt));
                total_read++;
            }
            pod5_free_read_batch(batch);
            global_row_idx += batch_row_count;
        }

        // BUG修复：发送足够数量的EOF标记（根据实际线程数）
        for (int i = 0; i < t_num + 2; ++i) {  // t_num个线程 + 冗余
            StreamingPacket eof_pkt;
            eof_pkt.is_eof = true;
            queue.push(std::move(eof_pkt));
        }
        // 停止队列，唤醒所有等待的线程
        queue.stop();

        pod5_close_and_free_reader(file);
        pod5_terminate();
    }

    static void processor_worker(int tid,
                                 BoundedQueue<StreamingPacket> &queue,
                                 int ds_factor,
                                 size_t prefix_len,
                                 spara *p,
                                 std::vector<std::vector<float>> &out_ada_segs,
                                 std::vector<std::string> &out_ada_seg_names,
                                 std::atomic<size_t> &total_processed) {
        std::vector<float> ds_signal;
        ds_signal.reserve(100000);

        while (true) {
            StreamingPacket pkt;
            if (!queue.pop(pkt)) break;
            if (pkt.is_eof) break;
            if (!pkt.valid) continue;

            process_signal(pkt.signal, pkt.read_id, ds_signal, ds_factor, prefix_len, p,
                          out_ada_segs, out_ada_seg_names);
            total_processed++;
        }
    }

    static void monitor_worker(std::atomic<size_t> &total_read,
                               std::atomic<size_t> &total_processed,
                               std::atomic<bool> &reader_done) {
        auto start = std::chrono::steady_clock::now();
        while (!reader_done) {
            std::this_thread::sleep_for(std::chrono::seconds(5));
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - start).count();
            std::cerr << "[Monitor] " << elapsed << "s | Read: " << total_read.load()
                      << " | Processed: " << total_processed.load() << "\n";
        }
    }

    static void process_signal(const std::vector<int16_t> &local_signal,
                               const std::string &str_read_id,
                               std::vector<float> &ds_signal,
                               int ds_factor,
                               size_t prefix_len,
                               spara *p,
                               std::vector<std::vector<float>> &out_ada_segs,
                               std::vector<std::string> &out_ada_seg_names) {
        downsampling(local_signal, ds_factor, ds_signal);
        if (ds_signal.empty()) return;

        int ada_peak_idx = find_max_idx(ds_signal, p->prefix_l);
        if (ada_peak_idx < 0 || static_cast<size_t>(ada_peak_idx) >= ds_signal.size()) return;

        std::vector<float> new_sig(ds_signal.begin() + ada_peak_idx, ds_signal.end());
        if (new_sig.empty()) return;

        zscore(new_sig);
        int x = find_polyA_st(new_sig, p->w, p->min_polyA_l_cutoff, p->sig_v_c1, p->sig_v_c2);
        if (x <= 0) return;

        long long begin_orig = static_cast<long long>(ada_peak_idx) * ds_factor;
        long long end_orig = (static_cast<long long>(ada_peak_idx) + x) * ds_factor;

        if (begin_orig < 0 || begin_orig >= static_cast<long long>(local_signal.size())) return;
        if (end_orig > static_cast<long long>(local_signal.size())) end_orig = local_signal.size();
        if (end_orig <= begin_orig) return;

        std::vector<float> ada_sig;
        ada_sig.reserve(static_cast<size_t>(end_orig - begin_orig));
        for (long long k = begin_orig; k < end_orig; ++k)
            ada_sig.push_back(static_cast<float>(local_signal[static_cast<size_t>(k)]));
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
