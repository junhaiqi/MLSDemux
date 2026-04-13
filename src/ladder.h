#ifndef LADDER_H
#define LADDER_H

#include <unordered_map>
#include <vector>
#include "demux.h"

// inline void ladder(std::unordered_map<int, int> &DemLadder, std::vector<std::string> &bar_labels, const std::vector<std::vector<int>> &top100_indices, const std::vector<std::string> &bc_names, const int topN = 3)
// {
//   for (size_t i = 0; i < top100_indices.size(); ++i)
//   {
//     std::string label = bar_labels[i];
//     if (label != "None")
//       continue;
//     std::unordered_map<std::string, int> h;
//     int tp = 0;
//     while (tp < topN)
//     {
//       // int st = tp * 10, ed = (tp + 1) * 10;
//       // for (size_t j = st; j < ed; ++j)
//       // {
//       //   std::string bc_label = decode_bc(bc_names[top100_indices[i][j]]);
//       //   h[bc_label]++;
//       // }

//       int st = tp * 10;
//       int ed = (tp + 1) * 10;

//       const auto &indices = top100_indices[i];

//       if (st >= (int)indices.size())
//           break;

//       int upper = std::min(ed, (int)indices.size());

//       for (int j = st; j < upper; ++j)
//       {
//           int idx = indices[j];
//           if (idx < 0 || idx >= (int)bc_names.size())
//               continue;
//           std::string bc_label = decode_bc(bc_names[idx]);
//           h[bc_label]++;
//       }

//       int c = 0;
//       for (auto &a : h)
//       {
//         if (a.second > c)
//         {
//           label = a.first;
//           c = a.second;
//         }
//       }
//       // std::cout << label << "\n";
//       if (h[label] >= DemLadder[ed])
//       {
//         // std::cout << ed << "\t" << h[label] << "\n";
//         break;
//       }
//       else
//       {
//         label = "None";
//       }
//       tp++;
//     }

//     bar_labels[i] = label;
//     // std::cerr << "**\t" << bar_labels[i] << "**\n";
//   }
// }

inline void ladder(
    const std::unordered_map<int, int> &DemLadder,   
    std::vector<std::string> &bar_labels,
    const std::vector<std::vector<int>> &top100_indices,
    const std::vector<std::string> &bc_names,
    const int topN = 5)
{
    for (size_t i = 0; i < top100_indices.size(); ++i)
    {
        if (bar_labels[i] != "None")
            continue;

        const auto &indices = top100_indices[i];
        if (indices.empty())
            continue;

        std::unordered_map<std::string, int> h;
        h.reserve(16);

        std::string label = "None";
        int tp = 0;

        int max_tp = indices.size() / 10;

        while (tp < topN && tp < max_tp)
        {
            int st = tp * 10;
            int ed = (tp + 1) * 10;

            int upper = std::min(ed, (int)indices.size());

            for (int j = st; j < upper; ++j)
            {
                int idx = indices[j];

                if (idx < 0 || idx >= (int)bc_names.size())
                    continue;

                std::string bc_label = decode_bc(bc_names[idx]);
                h[bc_label]++;
            }

            int best_count = 0;
            std::string best_label = "None";

            for (const auto &a : h)
            {
                if (a.second > best_count ||
                    (a.second == best_count && a.first < best_label))
                {
                    best_label = a.first;
                    best_count = a.second;
                }
            }

            auto it = DemLadder.find(ed);
            if (it == DemLadder.end())
            {
  
                tp++;
                continue;
            }

            int threshold = it->second;

            if (best_label != "None" && best_count >= threshold)
            {
                label = best_label;
                break;
            }

            tp++;
        }

        bar_labels[i] = label;
    }
}

// int TOPN = 15; // top 150
inline void get_ladder(const int &bar_num, const float &factor, std::unordered_map<int, int> &ladder, int TOPN = 15)
{
    // for (int i = 1; i < TOPN; ++i)
    // {
    //     int top_n = i * 10;
    //     int ava_num = top_n / bar_num + 1;
    //     int v = ava_num * factor + 1;
    //     v = v > top_n ? top_n : v;
    //     ladder[top_n] = v;
    //     if ( top_n > 100 )
    //         ladder[top_n] *= 0.80;
    // }
    ladder.clear();
    ladder.reserve(TOPN);

    for (int i = 1; i < TOPN; ++i)
    {
        int top_n = i * 10;

        int ava_num = top_n / bar_num + 1;

        int v = static_cast<int>(ava_num * factor + 1.0f);
        v = std::min(v, top_n);

        // if (top_n > 100)
        //     v = static_cast<int>(v * 0.80f);

        ladder[top_n] = v;
    }
}

#endif