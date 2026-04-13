#ifndef CMD_H
#define CMD_H

#include <iostream>

typedef struct
{

    size_t max_obs_trace;
    int ds_factor;
    int seg_running_stat_width1; // for downsampled signal
    int seg_running_stat_width2; // for RTA signal
    int bar_num_factor;
    int suffix_len, s1, s2, s3;

} dmx_opt_t;

void dmx_opt_init(const std::string &mode, dmx_opt_t *opt);

// inline int get_bar_num(const std::string &mode)
// {
//     if (mode == "WDX4_rna004_v0_4_4" || mode == "WDX4b_rna004_v0_4_6" || mode == "WDX4c_rna004_v0_4_6" || mode == "WDX4b_tRNA_rna004_v0_4_7")
//     {
//         return 4;
//     }

//     else if (mode == "WDX6_rna004_v0_4_4")
//     {
//         return 6;
//     }

//     else if (mode == "WDX8_rna004_v0_4_4")
//     {
//         return 8;
//     }

//     else if (mode == "WDX10_rna004_v0_4_4")
//     {
//         return 5;
//     }

//     else
//     {   
//         std::cerr << "Currently the mode can only be WDX4_rna004_v0_4_4, WDX4b_rna004_v0_4_6, WDX4c_rna004_v0_4_6, WDX6_rna004_v0_4_4, WDX8_rna004_v0_4_4, WDX10_rna004_v0_4_4, or WDX4b_tRNA_rna004_v0_4_7!\n";
//         return 0;
//     }
// }

#endif