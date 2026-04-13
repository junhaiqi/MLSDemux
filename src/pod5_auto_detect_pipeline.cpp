// ============================================================================
// pod5_auto_detect.cpp - Mode 6: Auto-detect disk type and select optimal strategy
// ============================================================================

#include "pod5.h"
#include <chrono>
#include <iostream>
#include <fstream>
#include <sstream>
#include <cstring>
#include <atomic>
#include <thread>
#include <queue>
#include <mutex>
#include <condition_variable>

class AutoDetectPod5Loader {
public:
    static void load_ada_segs_auto_detect(const std::string &pod5_path,
                                          size_t start_row,
                                          size_t end_row,
                                          const int &ds_factor,
                                          const size_t &prefix_len,
                                          const int &t_num,
                                          spara *p,
                                          std::vector<std::vector<float>> &ada_segs,
                                          std::vector<std::string> &ada_seg_names) {

        // Use static variables to cache detection result, only detect once
        static bool initialized = false;
        static bool cached_is_ssd = false;
        static std::string cached_device;

        if (!initialized) {
            cached_is_ssd = detect_disk_type(pod5_path, cached_device);
            initialized = true;
            std::cerr << "[AutoDetect] Device: " << cached_device
                      << ", Type: " << (cached_is_ssd ? "SSD" : "HDD")
                      << " (cached for all batches)" << std::endl;
        }

        bool is_ssd = cached_is_ssd;

        if (is_ssd) {
            std::cerr << "[AutoDetect] SSD detected -> Using multi-threaded reading (optimal for SSD)" << std::endl;
            load_ssd_version(pod5_path, start_row, end_row, ds_factor, prefix_len,
                            t_num, p, ada_segs, ada_seg_names);
        } else {
            std::cerr << "[AutoDetect] HDD detected -> Using producer-consumer pipelining (optimal for HDD)" << std::endl;
            load_hdd_version_producer_consumer(pod5_path, start_row, end_row, ds_factor, prefix_len,
                                               t_num, p, ada_segs, ada_seg_names);
        }
    }

private:
    // ========================================================================
    // Disk type detection (with device name output)
    // ========================================================================
    static bool detect_disk_type(const std::string &path, std::string& out_device) {
        out_device = "unknown";

        // Method 1: Check rotational file in /sys/block
        std::string device = get_block_device(path);
        if (!device.empty()) {
            out_device = "/dev/" + device;
            std::string rotational_file = "/sys/block/" + device + "/queue/rotational";
            std::ifstream f(rotational_file);
            if (f.good()) {
                int rotational = 1;
                f >> rotational;
                // rotational=0 indicates SSD/NVMe, 1 indicates HDD
                std::cerr << "[AutoDetect] Device " << out_device << " rotational=" << rotational
                          << " (0=SSD, 1=HDD)" << std::endl;
                return rotational == 0;
            }
        }

        // Method 2: Detect by device name (nvme = SSD, sd = could be HDD or SSD)
        if (!device.empty()) {
            out_device = "/dev/" + device;
            if (device.find("nvme") != std::string::npos) {
                std::cerr << "[AutoDetect] NVMe device detected -> SSD" << std::endl;
                return true;
            }
        }

        // Method 3: Determine by simple I/O test
        return test_io_pattern(path);
    }

    static std::string get_block_device(const std::string &path) {
        // Use df command to get device
        char buffer[256];
        std::string cmd = "df \"" + path + "\" 2>/dev/null | tail -1 | awk '{print $1}'";
        FILE* pipe = popen(cmd.c_str(), "r");
        if (!pipe) return "";

        std::string device = "";
        if (fgets(buffer, sizeof(buffer), pipe)) {
            device = buffer;
            // Clean up string
            device.erase(std::remove(device.begin(), device.end(), '\n'), device.end());
            device.erase(std::remove(device.begin(), device.end(), ' '), device.end());

            // Extract device name
            size_t pos = device.find_last_of('/');
            if (pos != std::string::npos) {
                device = device.substr(pos + 1);
            }

            // Remove partition number (e.g., sda1 -> sda, nvme0n1p1 -> nvme0n1)
            if (device.find("nvme") == 0) {
                // NVMe format: nvme0n1p1 -> nvme0n1
                size_t p_pos = device.find('p');
                if (p_pos != std::string::npos && p_pos > 5) {
                    device = device.substr(0, p_pos);
                }
            } else {
                // Regular SATA: sda1 -> sda
                while (!device.empty() && std::isdigit(device.back())) {
                    device.pop_back();
                }
            }
        }
        pclose(pipe);
        return device;
    }

    static bool test_io_pattern(const std::string &path) {
        std::cerr << "[AutoDetect] Testing I/O pattern to determine disk type..." << std::endl;

        // Read several random positions from the file and measure latency
        FILE* fp = fopen(path.c_str(), "rb");
        if (!fp) return false;

        // Get file size
        fseek(fp, 0, SEEK_END);
        size_t file_size = ftell(fp);
        if (file_size < 1024 * 1024) {  // Cannot test if file < 1MB
            fclose(fp);
            return false;
        }

        char buffer[4096];
        std::vector<size_t> positions = {
            0,
            file_size / 10,
            file_size / 5,
            file_size / 2
        };

        std::vector<long long> latencies;
        for (size_t pos : positions) {
            if (pos + 4096 > file_size) continue;

            auto start = std::chrono::steady_clock::now();
            fseek(fp, pos, SEEK_SET);
            [[maybe_unused]] auto bytes_read = fread(buffer, 1, 4096, fp);
            auto end = std::chrono::steady_clock::now();

            auto latency = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
            latencies.push_back(latency);
        }
        fclose(fp);

        if (latencies.empty()) return false;

        // Calculate average latency
        long long avg_latency = 0;
        for (auto l : latencies) avg_latency += l;
        avg_latency /= latencies.size();

        std::cerr << "[AutoDetect] Average random read latency: " << avg_latency << " us" << std::endl;

        // < 1000us (1ms) considered SSD, > 5000us (5ms) considered HDD
        bool is_ssd = avg_latency < 1000;
        std::cerr << "[AutoDetect] Detected as " << (is_ssd ? "SSD" : "HDD") << std::endl;
        return is_ssd;
    }

    // ========================================================================
    // SSD version: Use multi-threaded reading (Version 1 strategy)
    // ========================================================================
    static void load_ssd_version(const std::string &pod5_path,
                                 size_t start_row,
                                 size_t end_row,
                                 const int &ds_factor,
                                 const size_t &prefix_len,
                                 const int &t_num,
                                 spara *p,
                                 std::vector<std::vector<float>> &ada_segs,
                                 std::vector<std::string> &ada_seg_names) {
        // Use original Pod5Loader multi-threaded reading
        Pod5Loader loader(pod5_path);
        loader.load_ada_segs_range(pod5_path, start_row, end_row, ds_factor,
                                   prefix_len, t_num, p, ada_segs, ada_seg_names);
    }

    // Thread-local buffer
    struct ThreadLocalBuf {
        std::vector<float> ds_signal;
        std::vector<float> new_sig;
        std::vector<float> ada_sig;
        std::vector<float> t_scores;
        std::vector<int> cpts;
        std::vector<float> ada_seg;
    };

    struct SignalPacket {
        std::vector<int16_t> signal;
        std::string read_id;
    };

    // ========================================================================
    // HDD version: Producer-Consumer pipelining for maximum throughput
    // ========================================================================
    static void load_hdd_version_producer_consumer(const std::string &pod5_path,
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

        auto start_time = std::chrono::steady_clock::now();

        // Thread-safe queue for producer-consumer
        const size_t MAX_QUEUE_SIZE = 1000;  // Buffer up to 1000 reads
        std::queue<SignalPacket> packet_queue;
        std::mutex queue_mutex;
        std::condition_variable queue_cv;
        std::atomic<bool> done_reading{false};
        std::atomic<size_t> total_read{0};
        std::atomic<size_t> total_processed{0};
        std::atomic<size_t> produced_count{0};

        // Consumer results
        std::vector<std::vector<std::vector<float>>> thread_results(t_num);
        std::vector<std::vector<std::string>> thread_names(t_num);

        // Producer thread: Sequential HDD reading
        std::thread producer([&]() {
            Pod5FileReader_t *file = pod5_open_file(pod5_path.c_str());
            if (!file) {
                done_reading = true;
                queue_cv.notify_all();
                return;
            }

            size_t batch_count = 0;
            if (pod5_get_read_batch_count(&batch_count, file) != POD5_OK) {
                pod5_close_and_free_reader(file);
                done_reading = true;
                queue_cv.notify_all();
                return;
            }

            std::vector<int16_t> signal_buffer;
            signal_buffer.reserve(2000000);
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

                    // Add to queue (blocking if full)
                    {
                        std::unique_lock<std::mutex> lock(queue_mutex);
                        queue_cv.wait(lock, [&]() { return packet_queue.size() < MAX_QUEUE_SIZE || done_reading; });
                        packet_queue.push(std::move(pkt));
                        produced_count++;
                    }
                    queue_cv.notify_all();
                    total_read++;
                }

                pod5_free_read_batch(batch);
                global_row_idx += batch_row_count;
            }

            pod5_close_and_free_reader(file);
            pod5_terminate();

            done_reading = true;
            queue_cv.notify_all();
        });

        // Consumer threads: Parallel processing
        std::vector<std::thread> consumers;
        for (int tid = 0; tid < t_num; ++tid) {
            consumers.emplace_back([&, tid]() {
                ThreadLocalBuf buf;
                buf.ds_signal.reserve(100000);
                buf.new_sig.reserve(100000);
                buf.ada_sig.reserve(100000);

                std::vector<std::vector<float>> local_segs;
                std::vector<std::string> local_names;
                local_segs.reserve(1000);
                local_names.reserve(1000);

                while (true) {
                    SignalPacket pkt;
                    {
                        std::unique_lock<std::mutex> lock(queue_mutex);
                        queue_cv.wait(lock, [&]() { return !packet_queue.empty() || done_reading; });

                        if (packet_queue.empty() && done_reading) break;

                        if (!packet_queue.empty()) {
                            pkt = std::move(packet_queue.front());
                            packet_queue.pop();
                        } else {
                            continue;
                        }
                    }
                    queue_cv.notify_all();

                    process_one_signal(pkt.signal, pkt.read_id, ds_factor, p, buf, local_segs, local_names);
                    total_processed++;
                }

                thread_results[tid] = std::move(local_segs);
                thread_names[tid] = std::move(local_names);
            });
        }

        // Progress monitor thread
        std::thread monitor([&]() {
            while (!done_reading || total_processed < produced_count) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                size_t read = total_read.load();
                size_t proc = total_processed.load();
                std::cerr << "\r[HDD Pipeline] Read: " << read << " | Processed: " << proc
                          << " | Queue: " << (produced_count - proc) << "       " << std::flush;
            }
        });

        // Wait for completion
        producer.join();
        for (auto& t : consumers) t.join();
        monitor.join();

        // Merge results
        for (int i = 0; i < t_num; ++i) {
            ada_segs.insert(ada_segs.end(),
                           std::make_move_iterator(thread_results[i].begin()),
                           std::make_move_iterator(thread_results[i].end()));
            ada_seg_names.insert(ada_seg_names.end(),
                                thread_names[i].begin(),
                                thread_names[i].end());
        }

        auto total_end = std::chrono::steady_clock::now();
        auto total_sec = std::chrono::duration_cast<std::chrono::seconds>(total_end - start_time).count();
        std::cerr << "\n[HDD Pipeline] Done. Segments: " << ada_segs.size()
                  << ", Total time: " << total_sec << "s" << std::endl;
    }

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
