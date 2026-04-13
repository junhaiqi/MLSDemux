#include "pod5.h"
#include "pod5_loader_selector.h"  // Loader version selector
#include "seg.h"
#include <iostream>
#include <memory>
#include <chrono>
#include <iomanip>
#include <sys/time.h>
#include <sys/resource.h>
#include <unistd.h>

// Global flag to control loader output
bool g_silent_mode = false;

// test
#include "cmd.h"
#include "cudtw.cuh"
#include "demux.h"
#include "detect.h"
#include "ds.h"
#include "dtw.h"
// #include "fast5.h"
#include "fp.h"
#include "normalize.h"
// #include "sdtw.h"
#include "ketopt.h"
#include "utils.h"
#include "ladder.h"

// Performance statistics structure
struct PerfStats {
    std::chrono::time_point<std::chrono::steady_clock> start_time;
    struct rusage start_rusage;

    void record_start() {
        start_time = std::chrono::steady_clock::now();
        getrusage(RUSAGE_SELF, &start_rusage);
    }

    void print_summary() {
        auto end_time = std::chrono::steady_clock::now();
        struct rusage end_rusage;
        getrusage(RUSAGE_SELF, &end_rusage);

        auto wall_time = std::chrono::duration_cast<std::chrono::seconds>(end_time - start_time).count();
        auto wall_time_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();

        // Calculate CPU time (user + system)
        long cpu_sec = (end_rusage.ru_utime.tv_sec - start_rusage.ru_utime.tv_sec) +
                       (end_rusage.ru_stime.tv_sec - start_rusage.ru_stime.tv_sec);
        long cpu_usec = (end_rusage.ru_utime.tv_usec - start_rusage.ru_utime.tv_usec) +
                        (end_rusage.ru_stime.tv_usec - start_rusage.ru_stime.tv_usec);
        if (cpu_usec < 0) {
            cpu_sec--;
            cpu_usec += 1000000;
        }
        double cpu_time = cpu_sec + cpu_usec / 1000000.0;

        // Get memory usage (ru_maxrss is in KB on Linux)
        double max_rss_mb = end_rusage.ru_maxrss / 1024.0;

        std::cerr << "\n========================================" << std::endl;
        std::cerr << "Performance Statistics" << std::endl;
        std::cerr << "========================================" << std::endl;
        std::cerr << "Wall clock time:    " << wall_time << " s (" << wall_time_ms << " ms)" << std::endl;
        std::cerr << "CPU time:           " << cpu_time << " s" << std::endl;
        std::cerr << "Memory usage (RSS): " << max_rss_mb << " MB" << std::endl;
        std::cerr << "========================================" << std::endl;
    }
};

#define VERSION_MAJOR 1
#define VERSION_MINOR 0
#define VERSION_PATCH 0

/**
 * @brief Building a new model use the following function
 * @param dir_path A folder path containing 100 * $BarcodeNumber signal files in txt format (one signal value per line). The signal file can be named bc-1-1.txt, bc-1-2.txt,...,bc1-100.txt,...,bc-2-1.txt,...,bc-2-100.txt,...,bc-$BarcodeNumber-100.txt.
 * @param ori_path A folder containing all the output signals. It can be named after your model's name and placed in the `model` directory of this project.
 */
void get_rta_sigs(const std::string &dir_path, const std::string &ori_path) //
{
  // const std::string dir_path = "../../try_pod5/data/warpdemux_data/RNA004_BC/";
  // const std::string ori_path = "../../try_pod5/data/warpdemux_data/RNA004_BC_Seg_1000";
  create_folder(ori_path);

  std::vector<std::string> sig_names;
  std::vector<std::vector<float>> sigs, ds_sigs;
  load_expt_bcss(dir_path, sigs, sig_names);

  for (std::vector<float> &sig : sigs)
  {
    std::vector<float> ds_sig;
    f_downsampling(sig, 10, ds_sig);
    ds_sigs.emplace_back(ds_sig);
  }

  for (size_t i = 0; i < ds_sigs.size(); ++i)
  {
    if (ds_sigs[i].size() > 2500)
    {
      ds_sigs[i].resize(2500);
    }
  }

  int w = 3, min_polyA_l_cutoff = 30;
  float sig_v_c1 = 0.8, sig_v_c2 = 0.35;
  size_t prefix_l = 80;
  const int rta_len = 1000;

  for (size_t i = 0; i < ds_sigs.size(); ++i)
  {

    std::vector<float> t_scores;
    std::vector<int> cpts;

    int ada_peak_idx = find_max_idx(ds_sigs[i], prefix_l);
    std::vector<float> new_sig(ds_sigs[i].begin() + ada_peak_idx,
                               ds_sigs[i].end());
    int x = find_polyA_st(new_sig, w, min_polyA_l_cutoff, sig_v_c1, sig_v_c2);
    // std::cout << x << "\t" << sig_names[i] << "\t" << ada_peak_idx << "\n";

    if (x)
    {

      int true_pos = 10 * (ada_peak_idx + x);
      std::vector<float> ada_sig(sigs[i].begin() + ada_peak_idx * 10,
                                 sigs[i].begin() + (ada_peak_idx + x) * 10);
      int num = valid_cpts_w_cap_t_test(ada_sig, 1, 5, rta_len, t_scores, cpts);
      if (num < rta_len)
      {
        std::cerr << "The lenth of " << sig_names[i] << " Less than " << rta_len << "\n";
        continue;
      }
      std::sort(cpts.begin(), cpts.end());
      std::vector<float> ada_seg;
      get_seg_sig(ada_sig, cpts, ada_seg);
      zscore(ada_seg);

      const std::string f_name = ori_path + "/" + sig_names[i] + ".txt";
      write_sig_to_txt(ada_seg, f_name);
    }
  }
}

int main(int argc, char *argv[])
{
  // test_reseg_ori_sig();
  
  // if (argc != 3)
  // { 
  //   fprintf(stderr, "Create a `model` folder. Input a folder containing signal files (txt format) with corresponding barcodes, and output the `model` folder.\n");
  //   fprintf(stderr, "Usage: %s [Options:] <in.dir> <out.dir>\n", argv[0]);
  //   return 0;
  // } 
  // get_rta_sigs(argv[1], argv[2]);

  ketopt_t o = KETOPT_INIT;
  int32_t c;
  std::string out_demux_tsv = ""; // The output file of DMLDemux (tsv)
  std::string raw_sig_path = "";  // Input, it's a pod5 file or fast5 file
  std::string model_name = "";    // Input, model name

  // std::string failed_reads_file = ""; // All reads that failed demultiplexing
  int t_num = 4; // The thread number
  int batch_size = 4000;
  std::string m_path = ""; // The path of 'model'

  int suffix_len = 0, s1 = 0, s2 = 0, s3 = 0;
  while ((c = ketopt(&o, argc, argv, 1, "o:f:m:b:t:s:p:1:2:3:", 0)) >= 0)
  {
    if (c == 'o')
    {
      if (o.arg == 0)
      {
        fprintf(stderr, "Error: -o requires an argument.\n");
        return 1;
      }
      out_demux_tsv = o.arg;
    }
    else if (c == 'm')
    {
      if (o.arg == 0)
      {
        fprintf(stderr, "Error: -m requires an argument.\n");
        return 1;
      }
      model_name = o.arg;
    }

    else if (c == 's')
    {
      suffix_len = atoi(o.arg);
    }

    else if (c == '1')
    {
      s1 = atoi(o.arg);
    }

    else if (c == '2')
    {
      s2 = atoi(o.arg);
    }

    else if (c == '3')
    {
      s3 = atoi(o.arg);
    }
    // else if (c == 'f')
    // {
    //   failed_reads_file = o.arg;
    // }
    else if (c == 't')
    {
      t_num = atoi(o.arg);
    }

    else if (c == 'p')
    {
      m_path = o.arg;
    }

    else if (c == 'b')
    {
      batch_size = atoi(o.arg);
    }
  }

  if (out_demux_tsv.empty() || model_name.empty() || argc - o.ind < 1)
  {
    fprintf(stderr, "\n");
    fprintf(stderr, "Version %d.%d.%d\n", VERSION_MAJOR, VERSION_MINOR, VERSION_PATCH);
    fprintf(stderr, "Usage: %s [Options:] <in.pod5> -m <model> -o <out.tsv>\n", argv[0]);
    fprintf(stderr, "\n");
    fprintf(stderr, "User Options:\n");
    fprintf(stderr,
            "  -o STR     Specify the tsv file to record the demultiplexing results [`Required parameters`]\n");
    fprintf(stderr,
            "  -m STR     Specify the Demultiplexing model [`Required parameters`]. All models: WDX4_rna004_v1_0, WDX4b_rna004_v1_0, WDX4c_rna004_v1_0, WDX6_rna004_v1_0, WDX2_rna004_v1_0, WDX3_rna004_v1_0, WDX5_rna004_v1_0\n");
    // fprintf(stderr,
    //        "  -f STR     Specify the tsv file to record the demultiplexing results [default = None]\n");
    fprintf(stderr,
            "  -p STR     Specify the path to the `model` in this project. [Default = `../model/` ]\n");
    fprintf(stderr,
            "  -b STR     Specify the batch size. [Default = `4000`]\n");
    fprintf(stderr,
            "  -t INT     Specify the thread number [`Default = 4`]\n");

    fprintf(stderr, "\n");
    fprintf(stderr, "Developer Options:\n");
    fprintf(stderr, "  -s INT   Specify the suffix length (less than 1000) of the RTA signal used for demultiplexing [`Default = 800`]\n");
    fprintf(stderr, "  -1 INT   Specify the signal length used for demultiplexing at the first scale (should be less than the value of -2)\n");
    fprintf(stderr, "     `Default:` \n");
    fprintf(stderr, "       WDX2_rna004_v1_0\t\t350\n");
    fprintf(stderr, "       WDX3_rna004_v1_0\t\t350\n");
    fprintf(stderr, "       WDX4_rna004_v1_0\t\t350\n");
    fprintf(stderr, "       WDX4b_rna004_v1_0\t350\n");
    fprintf(stderr, "       WDX4c_rna004_v1_0\t350\n");
    fprintf(stderr, "       WDX5_rna004_v1_0\t\t350\n");
    fprintf(stderr, "       WDX6_rna004_v1_0\t\t350\n");
    
    fprintf(stderr, "  -2 INT   Specify the signal length used for demultiplexing at the second scale (should be less than the value of -3)]\n");
    fprintf(stderr, "     `Default:` \n");
    fprintf(stderr, "       WDX2_rna004_v1_0\t\t650\n");
    fprintf(stderr, "       WDX3_rna004_v1_0\t\t650\n");
    fprintf(stderr, "       WDX4_rna004_v1_0\t\t650\n");
    fprintf(stderr, "       WDX4b_rna004_v1_0\t650\n");
    fprintf(stderr, "       WDX4c_rna004_v1_0\t650\n");
    fprintf(stderr, "       WDX5_rna004_v1_0\t\t650\n");
    fprintf(stderr, "       WDX6_rna004_v1_0\t\t650\n");
    
    fprintf(stderr, "  -3 INT   Specify the signal length used for demultiplexing at the third scale\n");
    fprintf(stderr, "     `Default:` \n");
    fprintf(stderr, "       WDX2_rna004_v1_0\t\t700\n");
    fprintf(stderr, "       WDX3_rna004_v1_0\t\t700\n");
    fprintf(stderr, "       WDX4_rna004_v1_0\t\t700\n");
    fprintf(stderr, "       WDX4b_rna004_v1_0\t700\n");
    fprintf(stderr, "       WDX4c_rna004_v1_0\t700\n");
    fprintf(stderr, "       WDX5_rna004_v1_0\t\t700\n");
    fprintf(stderr, "       WDX6_rna004_v1_0\t\t700\n");

    return 1;
  }

  // Initialize performance statistics
  PerfStats perf_stats;
  perf_stats.record_start();

  dmx_opt_t *opt = new dmx_opt_t();
  dmx_opt_init(model_name, opt);

  if (suffix_len == 0)
  {
    suffix_len = opt->suffix_len;
  }

  if (suffix_len >= 1000 || suffix_len < 0)
  {
    std::cerr << "Warning: the value of -s must be less than 1000 and larger than 0 (Recommended more than 500)! It has been reset to default parameters!\n";
    suffix_len = opt->suffix_len;
  }

  if (s1 == 0)
  {
    s1 = opt->s1;
  }

  if (s1 >= 1000 || s1 < 0)
  {
    std::cerr << "Warning: the value of -1 must be less than 1000 and larger than 0 (Recommended more than 500)! It has been reset to default parameters!\n";
    s1 = opt->s1;
  }

  if (s2 == 0)
  {
    s2 = opt->s2;
  }

  if (s2 >= 1000 || s2 < 0)
  {
    std::cerr << "Warning: the value of -2 must be less than 1000 and larger than 0 (Recommended more than 500)! It has been reset to default parameters!\n";
    s2 = opt->s2;
  }

  if (s3 == 0)
  {
    s3 = opt->s3;
  }

  if (s3 >= 1000 || s3 < 0)
  {
    std::cerr << "Warning: the value of -3 must be less than 1000 and larger than 0 (Recommended more than 500)! It has been reset to default parameters!\n";
    s3 = opt->s3;
  }

  if (std::max(std::max(s1, s2), s3) > suffix_len)
  {
    std::cerr << "The value of -1, -2, -3 must be less than the value of -s!";
    return 0;
  }

  if (batch_size <= 0)
  {
    std::cerr << "The value of -b must be greater than the value of 0!";
    return 0;
  }

  if (batch_size >= 300000)
  {
    std::cerr << "warning: Too large a batch size value may result in the use of a large amount of memory and video memory!";
  }

  raw_sig_path = argv[o.ind];

  std::string message = "Loading model " + model_name + "...";
  log(message);
  std::vector<std::vector<float>> bcss;
  std::vector<std::string> bar_names;
  std::string cs_path = "../model/" + model_name;
  if (!m_path.empty())
  {
    cs_path = m_path + "/" + model_name;
  }
  load_expt_bcss(cs_path, bcss, bar_names);
  message = "The model is loaded.";
  // std::cerr << bcss.size() << "\n";
  log(message);

  message = "Reading squiggles from " + raw_sig_path + "...";
  log(message);

  std::unordered_map<std::string, std::string> dem_res;
  std::unordered_map<std::string, std::string> dem_hit_stage;

  std::unordered_map<int, int> l1, l2, l3;
  
  // get_ladder(opt->bar_num_factor, 2.5, l1);   
  // get_ladder(opt->bar_num_factor, 2.0, l2);  
  // get_ladder(opt->bar_num_factor, 1.8, l3); 
  
  get_ladder(opt->bar_num_factor, 2.2, l1);   
  get_ladder(opt->bar_num_factor, 2.0, l2);  
  get_ladder(opt->bar_num_factor, 1.8, l3); 

  size_t sig_num = get_pod5_read_count(raw_sig_path);
  message = std::to_string(sig_num) + " squiggles from " + raw_sig_path + " loaded.";
  log(message);
  spara sp;
  sp_opt_init(&sp);

  size_t total_batches = (sig_num + batch_size - 1) / batch_size;

  // Pre-detect disk type and show info before starting progress bar
  {
    std::cerr << "[AutoDetect] Detecting disk type..." << std::endl;
    char buffer[256];
    std::string cmd = "df \"" + raw_sig_path + "\" 2>/dev/null | tail -1 | awk '{print $1}'";
    FILE* pipe = popen(cmd.c_str(), "r");
    std::string device = "unknown";
    if (pipe && fgets(buffer, sizeof(buffer), pipe)) {
      device = buffer;
      device.erase(std::remove(device.begin(), device.end(), '\n'), device.end());
      size_t pos = device.find_last_of('/');
      if (pos != std::string::npos) device = device.substr(pos + 1);
      // Remove partition number
      if (device.find("nvme") == 0) {
        size_t p_pos = device.find('p');
        if (p_pos != std::string::npos && p_pos > 5) device = device.substr(0, p_pos);
      } else {
        while (!device.empty() && std::isdigit(device.back())) device.pop_back();
      }
    }
    if (pipe) pclose(pipe);

    // Check rotational
    std::string rotational_file = "/sys/block/" + device + "/queue/rotational";
    std::ifstream f(rotational_file);
    bool is_hdd = true;
    if (f.good()) {
      int rotational = 1;
      f >> rotational;
      is_hdd = (rotational == 1);
    } else if (device.find("nvme") != std::string::npos) {
      is_hdd = false;
    }

    std::cerr << "[AutoDetect] Device: /dev/" << device
              << ", Type: " << (is_hdd ? "HDD" : "SSD")
              << " -> Using " << (is_hdd ? "sequential reading (HDD optimal)" : "multi-threaded (SSD optimal)")
              << std::endl;
  }

  // Enable silent mode to prevent loader output from interfering with progress bar
  g_silent_mode = true;

  std::cerr << "Processing " << total_batches << " batches..." << std::endl;

  for (size_t batch_idx = 0; batch_idx < total_batches; ++batch_idx)
  {

    size_t start = batch_idx * batch_size;
    size_t end = std::min(start + batch_size, sig_num);

    std::vector<std::vector<float>> ada_segs;
    std::vector<std::string> ada_seg_names;

    // Use selected loader version (configured via pod5_loader_selector.h)
    LOADER_CALL(loader, raw_sig_path, start, end, opt->ds_factor,
                opt->max_obs_trace, t_num, &sp, ada_segs, ada_seg_names);

    for (const auto &name : ada_seg_names)
      dem_hit_stage[name] = "None";

    multi_scale_demux(ada_segs, bcss, suffix_len, dem_res, bar_names,
                      ada_seg_names, dem_hit_stage,
                      l1, l2, l3, s1, s2, s3, t_num, 0);

    // Update tqdm-like progress bar
    {
      float progress = static_cast<float>(batch_idx + 1) / static_cast<float>(total_batches);
      int pos = static_cast<int>(40 * progress);
      std::cerr << "\r[";
      for (int i = 0; i < 40; ++i) {
        if (i < pos) std::cerr << "█";
        else if (i == pos) std::cerr << "▶";
        else std::cerr << " ";
      }
      std::cerr << "] " << std::fixed << std::setprecision(1)
                << (progress * 100.0) << "% " << (batch_idx + 1) << "/" << total_batches << std::flush;
    }
  }

  // Disable silent mode after batch processing
  g_silent_mode = false;

  std::cerr << std::endl;
  message = raw_sig_path + " is fully demultiplexed!";
  log(message);

  std::ofstream out(out_demux_tsv, std::ios::out);
  if (!out.is_open())
  {
    std::cerr << "Error opening file: " << out_demux_tsv << std::endl;
    return 0;
  }
  for (auto &a : dem_res)
  {
    out << a.first << "\t" << a.second << "\t" << dem_hit_stage[a.first] << "\n";
  }
  out.close();

  // Print performance statistics
  perf_stats.print_summary();

  delete opt;
  return 0;
}
