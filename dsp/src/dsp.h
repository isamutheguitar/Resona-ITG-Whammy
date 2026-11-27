// dsp.h: state and entry points for Whammy DSP (org.itg.whammy-dsp).
#ifndef DSP_H
#define DSP_H

#include <stdint.h>

#include "params.h"

struct Dsp {
    // Parameters
    float pedal;        // 0..127 (0..2 = bypass, 3..127 = engaged)
    uint32_t mode;      // 0: +1oct, 1: +2oct, 2: -1oct, 3: -2oct
    float mix;          // 0..100 %

    // Derived targets & smoothing
    bool engaged;
    float dry_gain;
    float wet_gain;
    float engage_fade;       // 0.0 = 0-latency bypass, 1.0 = active (4 ms crossfade)
    float target_semitones;  // target bend in semitones
    float smooth_semitones;  // 15 ms LPF smoothed semitones

    // Sidechain 2nd-order Butterworth LPF (~600 Hz at 48 kHz)
    float lpf_b0, lpf_b1, lpf_b2;
    float lpf_a1, lpf_a2;
    float lpf_z1, lpf_z2;

    // 3x downsampled (16 kHz) YIN pitch detector (window = 256 samples = 16 ms, 2-phase 128 MACs/sample)
    static constexpr uint32_t kYinBufSize = 1024u;
    static constexpr uint32_t kYinBufMask = kYinBufSize - 1u;
    static constexpr uint32_t kYinWindow = 256u;
    static constexpr uint32_t kTauMin = 12u;   // ~1333 Hz
    static constexpr uint32_t kTauMax = 200u;  // ~80 Hz
    float yin_buf[kYinBufSize];
    float yin_diff[kTauMax + 1u];
    uint32_t yin_write;
    uint32_t yin_snap_write;
    uint32_t yin_ds_cnt;
    float yin_ds_acc;
    uint32_t yin_tau;
    uint32_t yin_half;
    float yin_partial_sum;
    float block_energy;
    uint32_t energy_cnt;
    float yin_running_sum;
    float last_period_16k;
    float cand_period_16k;
    uint32_t cand_count;

    // Attack transient detector
    float env_fast;
    float env_slow;
    uint32_t attack_hold;

    // Dual-bank crossfading dynamic-window PSOLA pitch shifter (window = 2 * T0, 3..28 ms)
    static constexpr uint32_t kDelaySize = 4096u;
    static constexpr uint32_t kDelayMask = kDelaySize - 1u;
    float delay_buf[kDelaySize];
    uint32_t delay_write;
    float phi_a;
    float win_a;
    float phi_b;
    float win_b;
    float xf_pos;
    bool xf_active;
    float target_win;
};

void dsp_init(Dsp &d);
void dsp_reset(Dsp &d);
void dsp_param(Dsp &d, uint32_t index, float value);
void dsp_process(Dsp &d, const float *in, float *out, uint32_t frames);

#endif
