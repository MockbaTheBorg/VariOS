#ifndef JP_TABLES_H
#define JP_TABLES_H

#include <stdint.h>

/* the tables of JP8000.DAT, in the order Tools/rom/modjp8000/jp8000rom.py writes them */
struct jp_tables {
    uint16_t time[129], level[129], amp_lfo[129], bal_gain[129], reso_comp[129], key_follow[129], cutoff[129],
             reso[129], flt_lfo[129], flt_depth[129], flt_sustain[129], glide_amp[14], glide_flt[14], mode_addr[8],
             exp_hi[8], exp_lo[256], detune[128], range[51], fine[101], wide[128], balance[128], velocity[128],
             lfo1_rate[128], lfo2_rate[128], fade_rate[128], fade_curve[65], penv_depth[128], plfo_depth[128], xmod[128],
             porta_rate[128], pan_l[129], pan_r[129];
};

#endif
