#ifndef POD5_LOADER_H
#define POD5_LOADER_H

#include <stdint.h> // for int16_t
#include <string>
#include <vector>
#include "seg.h"
#include "ds.h"
#include <omp.h>
#include "utils.h"
#include "pod5_format/c_api.h"
#include <functional>

typedef struct SegParameter
{
  // Sliding window size
  int w;

  // Minimum cutoff for polyA length
  int min_polyA_l_cutoff;

  // Signal value cutoffs
  float sig_v_c1;
  float sig_v_c2;

  // Prefix length used for searching peaks
  size_t prefix_l;

  // Segmentation length
  // RTA signal is segmented into a compressed signal with length 1000
  int seg_len;

} spara;

inline void sp_opt_init(spara *opt)
{
  opt->w = 3;
  opt->min_polyA_l_cutoff = 30;
  opt->sig_v_c1 = 0.8f;
  opt->sig_v_c2 = 0.35f;
  opt->prefix_l = 80;
  opt->seg_len = 1000;
}

inline std::string uuid_to_string(const uint8_t *uuid)
{
  char buf[37];
  snprintf(
      buf, sizeof(buf),
      "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
      uuid[0], uuid[1], uuid[2], uuid[3], uuid[4], uuid[5], uuid[6], uuid[7],
      uuid[8], uuid[9], uuid[10], uuid[11], uuid[12], uuid[13], uuid[14],
      uuid[15]);
  return buf;
}

class Pod5Loader
{
public:
  explicit Pod5Loader(const std::string &pod5_path);
  void load_all(size_t prefix = 0);
  void load_ada_segs_for_drs(const std::string &pod5_path, const int &ds_factor, const size_t &prefix_len, const int &t_num, spara *p, std::vector<std::vector<float>> &ada_segs, std::vector<std::string> &ada_seg_names);
  void load_ada_segs_range(const std::string &pod5_path,
                           size_t start_row,
                           size_t end_row,
                           const int &ds_factor,
                           const size_t &prefix_len,
                           const int &t_num,
                           spara *p,
                           std::vector<std::vector<float>> &ada_segs,
                           std::vector<std::string> &ada_seg_names);
  std::vector<std::vector<int16_t>> &signals()
  {
    return signals_;
  }
  // const std::vector<std::vector<int16_t>> &signals() const { return signals_; }
  const std::vector<std::string> &read_ids() const { return read_ids_; }
  size_t count() const { return read_ids_.size(); }

private:
  std::vector<std::vector<int16_t>> signals_;
  std::vector<std::string> read_ids_;
  std::string pod5_path_;
};

inline size_t get_pod5_read_count(const std::string &pod5_path)
{
  if (pod5_init() != POD5_OK)
  {
    throw std::runtime_error("Failed to initialize POD5 library");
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

  size_t total_reads = 0;
  for (size_t batch_idx = 0; batch_idx < batch_count; ++batch_idx)
  {
    Pod5ReadRecordBatch_t *batch = nullptr;
    if (pod5_get_read_batch(&batch, file, batch_idx) != POD5_OK || !batch)
      continue;

    size_t batch_row_count = 0;
    if (pod5_get_read_batch_row_count(&batch_row_count, batch) == POD5_OK)
      total_reads += batch_row_count;

    pod5_free_read_batch(batch);
  }

  pod5_close_and_free_reader(file);
  pod5_terminate();

  return total_reads;
}

#endif // POD5_LOADER_H