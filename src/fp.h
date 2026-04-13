/* Process Files */
#ifndef FP_H
#define FP_H

#include "normalize.h"
#include <dirent.h>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/types.h>
#include <vector>

#include <cstdlib>    // for EXIT_SUCCESS / EXIT_FAILURE
#include <cstring>    // for strerror
#include <errno.h>    // for errno
#include <sys/stat.h> // for mkdir

inline bool folder_exists(const std::string &path)
{
  struct stat info;
  if (stat(path.c_str(), &info) != 0)
  {
    return false;
  }
  else if (info.st_mode & S_IFDIR)
  {
    return true;
  }
  return false;
}

inline bool create_folder(const std::string &path)
{
#if defined(_WIN32)
  int ret = mkdir(path.c_str());
#else
  mode_t mode = 0755;
  int ret = mkdir(path.c_str(), mode);
#endif
  if (ret == 0 || errno == EEXIST)
  {
    return true;
  }
  else
  {
    std::cerr << "Create Folder Error: " << std::strerror(errno) << std::endl;
    return false;
  }
}

inline std::string get_file_name(const std::string &path)
{
  size_t last_slash = path.find_last_of("/\\");
  size_t start_pos = (last_slash == std::string::npos) ? 0 : last_slash + 1;
  size_t last_dot = path.find_last_of(".");
  if (last_dot == std::string::npos || last_dot < start_pos)
  {
    return path.substr(start_pos);
  }
  return path.substr(start_pos, last_dot - start_pos);
}

inline void read_sig(const std::string &fn, std::vector<float> &sig)
{

  std::ifstream sig_file(fn);
  if (!sig_file.is_open())
  {
    std::cerr << "Failed to open " << fn << "!" << std::endl;
    return;
  }

  float value;
  while (sig_file >> value)
  {
    sig.emplace_back(value);
  }
  sig_file.close();
}

/* read expected barcode signals/adapter signal from $dir_path and normalize
 * them */
inline void load_expt_bcss(const std::string &dir_path,
                           std::vector<std::vector<float>> &bcss,
                           std::vector<std::string> &bcss_names)
{
  DIR *dir;
  struct dirent *ent;
  if ((dir = opendir(dir_path.c_str())) != NULL)
  {
    while ((ent = readdir(dir)) != NULL)
    {
      std::string filename = ent->d_name;
      if (filename != "." && filename != "..")
      {
        std::string fullpath = dir_path + "/" + filename;
        std::vector<float> this_sig;
        read_sig(fullpath, this_sig);
        zscore(this_sig);
        bcss.emplace_back(this_sig);
        bcss_names.emplace_back(get_file_name(filename));
      }
    }
    closedir(dir);
  }
}

inline void get_all_file_names(const std::string &dir_path,
                               std::vector<std::string> &total_names)
{
  DIR *dir;
  struct dirent *ent;
  if ((dir = opendir(dir_path.c_str())) != NULL)
  {
    while ((ent = readdir(dir)) != NULL)
    {
      std::string filename = ent->d_name;
      if (filename != "." && filename != "..")
      {
        std::string fullpath = dir_path + "/" + filename;
        total_names.emplace_back(fullpath);
      }
    }
    closedir(dir);
  }
}

inline void write_sig_to_txt(const std::vector<float> &data,
                             const std::string &filename)
{

  std::ofstream outfile(filename);

  if (!outfile.is_open())
  {
    std::cerr << "Failed Open: " << filename << std::endl;
    return;
  }

  for (const auto &value : data)
  {
    outfile << value << "\n";
  }

  outfile.close();
}

inline std::string to_lowercase(const std::string &str)
{
  std::string lower = str;
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](unsigned char c)
                 { return std::tolower(c); });
  return lower;
}

inline int detect_file_format(const std::string &filename)
{
  size_t dot_pos = filename.rfind('.');
  if (dot_pos == std::string::npos)
  {
    return -2;
  }

  std::string ext = to_lowercase(filename.substr(dot_pos + 1));
  if (ext == "fast5")
  {
    return 1;
  }
  else if (ext == "pod5")
  {
    return 2;
  }
  else
  {
    return -1;
  }
}

#endif // !FP_H