#include "cmd.h"

void dmx_opt_init(const std::string &mode, dmx_opt_t *opt)
{

if (mode == "WDX4_rna004_v1_0")
    { // sampling rate: 4000/130 = 30
        opt->max_obs_trace = 25000;
        opt->ds_factor = 10;
        opt->seg_running_stat_width1 = 45;
        opt->seg_running_stat_width2 = 3;
        opt->bar_num_factor = 4;
        opt->suffix_len = 800;
        opt->s1 = 350;
        opt->s2 = 650;
        opt->s3 = 700;
    }
    
    else if (mode == "WDX4b_rna004_v1_0")
    {
        opt->max_obs_trace = 25000;
        opt->ds_factor = 10;
        opt->seg_running_stat_width1 = 45;
        opt->seg_running_stat_width2 = 3;
        opt->bar_num_factor = 4;
        opt->suffix_len = 800;
        opt->s1 = 350;
        opt->s2 = 650;
        opt->s3 = 700;
    }
    
    else if (mode == "WDX4c_rna004_v1_0")
    {
        opt->max_obs_trace = 25000;
        opt->ds_factor = 10;
        opt->seg_running_stat_width1 = 45;
        opt->seg_running_stat_width2 = 3;
        opt->bar_num_factor = 4;
        opt->suffix_len = 800;
        opt->s1 = 350;
        opt->s2 = 650;
        opt->s3 = 700;
    }

    else if (mode == "WDX2_rna004_v1_0")
    {
        opt->max_obs_trace = 25000;
        opt->ds_factor = 10;
        opt->seg_running_stat_width1 = 45;
        opt->seg_running_stat_width2 = 3;
        opt->bar_num_factor = 4;
        opt->suffix_len = 800;
        opt->s1 = 350;
        opt->s2 = 650;
        opt->s3 = 700;
    }

    else if (mode == "WDX3_rna004_v1_0")
    {
        opt->max_obs_trace = 25000;
        opt->ds_factor = 10;
        opt->seg_running_stat_width1 = 45;
        opt->seg_running_stat_width2 = 3;
        opt->bar_num_factor = 4;
        opt->suffix_len = 800;
        opt->s1 = 350;
        opt->s2 = 650;
        opt->s3 = 700;
    }

    else if (mode == "WDX5_rna004_v1_0")
    {
        opt->max_obs_trace = 25000;
        opt->ds_factor = 10;
        opt->seg_running_stat_width1 = 45;
        opt->seg_running_stat_width2 = 3;
        opt->bar_num_factor = 5;
        opt->suffix_len = 800;
        opt->s1 = 350;
        opt->s2 = 650;
        opt->s3 = 700;
    }

    else if (mode == "WDX6_rna004_v1_0")
    {
        opt->max_obs_trace = 25000;
        opt->ds_factor = 10;
        opt->seg_running_stat_width1 = 45;
        opt->seg_running_stat_width2 = 3;
        opt->bar_num_factor = 5;
        opt->suffix_len = 800;
        opt->s1 = 350;  
        opt->s2 = 650;  
        opt->s3 = 700;  
    }

    
    else
    {
        std::cerr << "Currently the mode can only be WDX4_rna004_v1_0, WDX4b_rna004_v1_0, WDX4c_rna004_v1_0, WDX6_rna004_v1_0, WDX2_rna004_v1_0, WDX3_rna004_v1_0, WDX5_rna004_v1_0\n";
        exit(-1);
    }
}
