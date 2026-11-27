// dsp.cpp: Whammy DSP implementation (Full-16kHz 2-Phase YIN + Accurate Octave-Guard + Dual-Bank Crossfade PSOLA).
#include "dsp.h"

#include <resona/math.h>

namespace {

static constexpr float kSampleRate = 48000.0f;
static constexpr float kYinSampleRate = 16000.0f;
static constexpr float kNoiseGatePower = 1.0e-6f;     // -60 dB RMS squared
static constexpr float kYinThreshold = 0.12f;         // Hold during attack noise (d' >= 0.12)
static constexpr float kWinMinSamples = 144.0f;       // 3.0 ms at 48 kHz
static constexpr float kWinMaxSamples = 1344.0f;      // 28.0 ms at 48 kHz
static constexpr float kDefaultWinSamples = 480.0f;   // 10.0 ms default
static constexpr float kBaseDelay = 32.0f;
static constexpr float kEngageFadeStep = 1.0f / 192.0f;   // 4.0 ms (192 samples) crossfade
static constexpr float kWinXfadeStep = 1.0f / 288.0f;     // 6.0 ms (288 samples) window bank crossfade
static constexpr float kSemiSmoothAlpha = 0.001388f;      // ~15 ms time constant at 48 kHz
static constexpr uint32_t kAttackHoldSamples = 600u;      // 12.5 ms attack transient hold

static const float kModeMaxSemitones[4] = {
    12.0f,   // 0: UP +1 OCT
    24.0f,   // 1: UP +2 OCT
    -12.0f,  // 2: DN -1 OCT
    -24.0f,  // 3: DN -2 OCT
};

static inline float clampf(float x, float lo, float hi)
{
    if (!(x == x)) {
        return 0.0f;
    }
    return x < lo ? lo : (x > hi ? hi : x);
}

static inline int clampi(int x, int lo, int hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

static void update_mix_gains(Dsp &d)
{
    const float m = clampf(d.mix, 0.0f, 100.0f);
    if (m <= 50.0f) {
        d.dry_gain = 1.0f;
        d.wet_gain = m * 0.02f;
    } else {
        d.dry_gain = (100.0f - m) * 0.02f;
        d.wet_gain = 1.0f;
    }
}

static void update_pedal_state(Dsp &d)
{
    const float p = clampf(d.pedal, 0.0f, 127.0f);
    if (p < 2.5f) {
        d.engaged = false;
        d.target_semitones = 0.0f;
    } else {
        d.engaged = true;
        const float norm = clampf((p - 3.0f) / 124.0f, 0.0f, 1.0f);
        const uint32_t m = d.mode < 4u ? d.mode : 0u;
        d.target_semitones = kModeMaxSemitones[m] * norm;
    }
}

static void compute_lpf_coeffs(Dsp &d)
{
    // 2nd-order Butterworth LPF at fc = 600 Hz, fs = 48000 Hz
    const float fc = 600.0f;
    const float w0 = 2.0f * RESONA_PI * fc / kSampleRate;
    const float cos_w0 = resona_cosf(w0);
    const float sin_w0 = resona_sinf(w0);
    const float alpha = sin_w0 / 1.41421356f;  // Q = 1 / sqrt(2)
    const float a0_inv = 1.0f / (1.0f + alpha);

    d.lpf_b0 = ((1.0f - cos_w0) * 0.5f) * a0_inv;
    d.lpf_b1 = (1.0f - cos_w0) * a0_inv;
    d.lpf_b2 = d.lpf_b0;
    d.lpf_a1 = (-2.0f * cos_w0) * a0_inv;
    d.lpf_a2 = (1.0f - alpha) * a0_inv;
}

static uint32_t find_local_min_in_range(const float *diff, uint32_t lo, uint32_t hi, float *out_val)
{
    if (lo < Dsp::kTauMin) lo = Dsp::kTauMin;
    if (hi > Dsp::kTauMax) hi = Dsp::kTauMax;
    if (lo > hi) lo = hi;
    uint32_t best = lo;
    float best_val = diff[lo];
    for (uint32_t t = lo + 1u; t <= hi; ++t) {
        if (diff[t] < best_val) {
            best_val = diff[t];
            best = t;
        }
    }
    *out_val = best_val;
    return best;
}

static void finish_yin_and_update_window(Dsp &d)
{
    uint32_t best_tau = 0u;
    float min_val = 1.0e9f;
    uint32_t min_tau = Dsp::kTauMin;

    for (uint32_t tau = Dsp::kTauMin; tau < Dsp::kTauMax; ++tau) {
        const float val = d.yin_diff[tau];
        if (val < min_val) {
            min_val = val;
            min_tau = tau;
        }
        if (val < kYinThreshold) {
            while (tau + 1u < Dsp::kTauMax && d.yin_diff[tau + 1u] < d.yin_diff[tau]) {
                ++tau;
            }
            best_tau = tau;
            break;
        }
    }

    if (best_tau == 0u) {
        if (min_val < 0.20f && d.last_period_16k > 0.0f) {
            const float r = (float)min_tau / d.last_period_16k;
            if (r >= 0.80f && r <= 1.25f) {
                best_tau = min_tau;
            } else {
                return;
            }
        } else {
            return;
        }
    }

    // Octave-error guard 1: Only check 2*tau / 3*tau if best_tau dip is imperfect (>= 0.025)
    // so clean fundamental notes never drop an octave down due to subsample quantization.
    if (d.yin_diff[best_tau] >= 0.025f) {
        if (best_tau * 2u <= Dsp::kTauMax) {
            const uint32_t d_lo = best_tau * 2u > 2u ? best_tau * 2u - 2u : Dsp::kTauMin;
            const uint32_t d_hi = best_tau * 2u + 2u;
            float val_2x = 1.0f;
            const uint32_t tau_2x = find_local_min_in_range(d.yin_diff, d_lo, d_hi, &val_2x);
            if (val_2x < 0.12f && val_2x < d.yin_diff[best_tau] * 0.65f) {
                best_tau = tau_2x;
            }
        }
        if (best_tau * 3u <= Dsp::kTauMax) {
            const uint32_t d_lo = best_tau * 3u > 2u ? best_tau * 3u - 2u : Dsp::kTauMin;
            const uint32_t d_hi = best_tau * 3u + 2u;
            float val_3x = 1.0f;
            const uint32_t tau_3x = find_local_min_in_range(d.yin_diff, d_lo, d_hi, &val_3x);
            if (val_3x < 0.12f && val_3x < d.yin_diff[best_tau] * 0.65f) {
                best_tau = tau_3x;
            }
        }
    }

    // Octave-error guard 2: Prevent sudden jump to half-period (1 octave up) or 2x/3x period during sustain
    if (d.last_period_16k > 0.0f) {
        const float ratio = (float)best_tau / d.last_period_16k;
        if ((ratio > 0.44f && ratio < 0.58f) || ratio > 1.75f) {
            const uint32_t p_lo = (uint32_t)(d.last_period_16k * 0.88f);
            const uint32_t p_hi = (uint32_t)(d.last_period_16k * 1.12f);
            float val_prev = 1.0f;
            const uint32_t tau_prev = find_local_min_in_range(d.yin_diff, p_lo, p_hi, &val_prev);
            if (val_prev < 0.18f && (ratio > 1.75f || d.yin_diff[best_tau] > val_prev * 0.60f)) {
                best_tau = tau_prev;
            }
        }
    }

    // Parabolic interpolation for subsample period accuracy
    float tau_est = (float)best_tau;
    if (best_tau > Dsp::kTauMin && best_tau < Dsp::kTauMax) {
        const float s0 = d.yin_diff[best_tau - 1u];
        const float s1 = d.yin_diff[best_tau];
        const float s2 = d.yin_diff[best_tau + 1u];
        const float denom = 2.0f * (s0 - 2.0f * s1 + s2);
        if (resona_fabsf(denom) > 1.0e-9f) {
            const float delta = (s0 - s2) / denom;
            if (delta > -1.0f && delta < 1.0f) {
                tau_est += delta;
            }
        }
    }

    if (tau_est < (float)Dsp::kTauMin || tau_est > (float)Dsp::kTauMax) {
        return;
    }

    // 2-cycle confirmation for large pitch jumps (> 25%) when already tracking
    if (d.last_period_16k > 0.0f) {
        const float rel = tau_est / d.last_period_16k;
        if (rel < 0.80f || rel > 1.25f) {
            const float cand_rel = (d.cand_period_16k > 0.0f) ? (tau_est / d.cand_period_16k) : 0.0f;
            if (d.cand_count >= 1u && cand_rel >= 0.85f && cand_rel <= 1.18f) {
                d.cand_count = 0u;
            } else {
                d.cand_period_16k = tau_est;
                d.cand_count = 1u;
                return;
            }
        } else {
            d.cand_count = 0u;
        }
    }

    d.last_period_16k = tau_est;

    // Convert 16 kHz period to 48 kHz samples, then set dynamic window = 2 * T0 (3..28 ms)
    const float t0_48k = tau_est * (kSampleRate / kYinSampleRate);
    d.target_win = clampf(2.0f * t0_48k, kWinMinSamples, kWinMaxSamples);
}

static void step_yin_incremental(Dsp &d)
{
    if (d.yin_tau <= Dsp::kTauMax) {
        // Full 16 kHz 256-sample YIN split across 2 samples per lag (128 MACs/sample, zero aliasing)
        const uint32_t mask = Dsp::kYinBufMask;
        const uint32_t tau = d.yin_tau;

        if (tau == 1u && d.yin_half == 0u) {
            d.yin_snap_write = d.yin_write;
            d.yin_running_sum = 0.0f;
        }
        const uint32_t w_base = d.yin_snap_write;

        if (d.yin_half == 0u) {
            float sum = 0.0f;
            for (uint32_t j = 0u; j < 128u; ++j) {
                const float x0 = d.yin_buf[(w_base - 1u - j) & mask];
                const float x1 = d.yin_buf[(w_base - 1u - j - tau) & mask];
                const float diff = x0 - x1;
                sum += diff * diff;
            }
            d.yin_partial_sum = sum;
            d.yin_half = 1u;
        } else {
            float sum = d.yin_partial_sum;
            for (uint32_t j = 128u; j < Dsp::kYinWindow; ++j) {
                const float x0 = d.yin_buf[(w_base - 1u - j) & mask];
                const float x1 = d.yin_buf[(w_base - 1u - j - tau) & mask];
                const float diff = x0 - x1;
                sum += diff * diff;
            }
            d.yin_running_sum += sum;
            if (d.yin_running_sum > 1.0e-12f) {
                d.yin_diff[tau] = sum * ((float)tau / d.yin_running_sum);
            } else {
                d.yin_diff[tau] = 1.0f;
            }
            d.yin_half = 0u;
            ++d.yin_tau;
        }
    } else {
        const float mean_power = (d.energy_cnt > 0u) ? (d.block_energy / (float)d.energy_cnt) : 0.0f;
        d.block_energy = 0.0f;
        d.energy_cnt = 0u;
        d.yin_tau = 1u;
        d.yin_half = 0u;
        if (mean_power <= kNoiseGatePower) {
            d.last_period_16k = 0.0f;
            d.cand_count = 0u;
        } else if (d.attack_hold == 0u) {
            finish_yin_and_update_window(d);
        }
    }
}

static inline float read_delay_linear(const Dsp &d, float delay_samples)
{
    const float pos = (float)d.delay_write - delay_samples;
    const int i0 = (int)pos - (pos < 0.0f ? 1 : 0);
    const float frac = pos - (float)i0;
    const uint32_t idx0 = (uint32_t)i0 & Dsp::kDelayMask;
    const uint32_t idx1 = (idx0 + 1u) & Dsp::kDelayMask;
    return d.delay_buf[idx0] + frac * (d.delay_buf[idx1] - d.delay_buf[idx0]);
}

static inline float process_dual_tap_bank(const Dsp &d, float &phi, float win, float ratio)
{
    const float phase_inc = (1.0f - ratio) / win;
    phi += phase_inc;
    if (phi >= 1.0f) {
        phi -= 1.0f;
    } else if (phi < 0.0f) {
        phi += 1.0f;
    }

    const float p0 = phi;
    float p1 = p0 + 0.5f;
    if (p1 >= 1.0f) {
        p1 -= 1.0f;
    }

    const float s0 = read_delay_linear(d, kBaseDelay + p0 * win);
    const float s1 = read_delay_linear(d, kBaseDelay + p1 * win);
    const float w0 = 0.5f * (1.0f - resona_cosf(2.0f * RESONA_PI * p0));
    const float w1 = 1.0f - w0;
    return w0 * s0 + w1 * s1;
}

}  // namespace

void dsp_init(Dsp &d)
{
    d.pedal = 0.0f;
    d.mode = 0u;
    d.mix = 100.0f;
    update_mix_gains(d);
    update_pedal_state(d);
    compute_lpf_coeffs(d);
    dsp_reset(d);
}

void dsp_reset(Dsp &d)
{
    d.engage_fade = d.engaged ? 1.0f : 0.0f;
    d.smooth_semitones = d.target_semitones;

    d.lpf_z1 = 0.0f;
    d.lpf_z2 = 0.0f;

    for (uint32_t i = 0u; i < Dsp::kYinBufSize; ++i) {
        d.yin_buf[i] = 0.0f;
    }
    for (uint32_t i = 0u; i <= Dsp::kTauMax; ++i) {
        d.yin_diff[i] = 0.0f;
    }
    d.yin_diff[0] = 1.0f;
    d.yin_write = 0u;
    d.yin_snap_write = 0u;
    d.yin_ds_cnt = 0u;
    d.yin_ds_acc = 0.0f;
    d.yin_tau = 1u;
    d.yin_half = 0u;
    d.yin_partial_sum = 0.0f;
    d.block_energy = 0.0f;
    d.energy_cnt = 0u;
    d.yin_running_sum = 0.0f;
    d.last_period_16k = 0.0f;
    d.cand_period_16k = 0.0f;
    d.cand_count = 0u;
    d.env_fast = 0.0f;
    d.env_slow = 0.0f;
    d.attack_hold = 0u;

    for (uint32_t i = 0u; i < Dsp::kDelaySize; ++i) {
        d.delay_buf[i] = 0.0f;
    }
    d.delay_write = 0u;
    d.phi_a = 0.0f;
    d.win_a = kDefaultWinSamples;
    d.phi_b = 0.0f;
    d.win_b = kDefaultWinSamples;
    d.xf_pos = 0.0f;
    d.xf_active = false;
    d.target_win = kDefaultWinSamples;
}

void dsp_param(Dsp &d, uint32_t index, float value)
{
    switch (index) {
    case P_PEDAL:
        d.pedal = clampf(value, 0.0f, 127.0f);
        update_pedal_state(d);
        break;
    case P_MODE:
        d.mode = (uint32_t)clampi((int)(value + 0.5f), 0, 3);
        update_pedal_state(d);
        break;
    case P_MIX:
        d.mix = clampf(value, 0.0f, 100.0f);
        update_mix_gains(d);
        break;
    default:
        break;
    }
}

void dsp_process(Dsp &d, const float *in, float *out, uint32_t frames)
{
    for (uint32_t i = 0u; i < frames; ++i) {
        const float x = clampf(in[i], -8.0f, 8.0f);
        const float p_inst = x * x;

        // Attack transient detector: hold only on rising edge when already playing
        d.env_fast += 0.05f * (p_inst - d.env_fast);
        d.env_slow += 0.0008f * (p_inst - d.env_slow);
        if (d.attack_hold > 0u) {
            --d.attack_hold;
        } else if (d.last_period_16k > 0.0f && d.env_fast > d.env_slow * 6.0f && d.env_fast > 1.0e-4f) {
            d.attack_hold = kAttackHoldSamples;
        }

        // Background sidechain LPF + 3-sample averaged 16 kHz YIN tracking
        const float y_lpf = d.lpf_b0 * x + d.lpf_z1;
        d.lpf_z1 = d.lpf_b1 * x - d.lpf_a1 * y_lpf + d.lpf_z2;
        d.lpf_z2 = d.lpf_b2 * x - d.lpf_a2 * y_lpf;

        d.yin_ds_acc += y_lpf;
        if (++d.yin_ds_cnt >= 3u) {
            d.yin_ds_cnt = 0u;
            d.yin_buf[d.yin_write] = d.yin_ds_acc * (1.0f / 3.0f);
            d.yin_ds_acc = 0.0f;
            d.yin_write = (d.yin_write + 1u) & Dsp::kYinBufMask;
        }

        d.block_energy += p_inst;
        ++d.energy_cnt;
        step_yin_incremental(d);

        // Always keep delay line fed so engagement at frame 0 is click-free
        d.delay_buf[d.delay_write] = x;

        // 4 ms auto-engage crossfade
        if (d.engaged) {
            d.engage_fade += kEngageFadeStep;
            if (d.engage_fade > 1.0f) {
                d.engage_fade = 1.0f;
            }
        } else {
            d.engage_fade -= kEngageFadeStep;
            if (d.engage_fade < 0.0f) {
                d.engage_fade = 0.0f;
            }
        }

        // Smooth semitones (15 ms LPF)
        d.smooth_semitones += kSemiSmoothAlpha * (d.target_semitones - d.smooth_semitones);

        if (d.engage_fade <= 0.0f) {
            d.win_a = d.target_win;
            d.win_b = d.target_win;
            d.xf_active = false;
            d.xf_pos = 0.0f;
            d.delay_write = (d.delay_write + 1u) & Dsp::kDelayMask;
            out[i] = x;
            continue;
        }

        const float ratio = clampf(resona_exp2f(d.smooth_semitones / 12.0f), 0.25f, 4.0f);

        // Dual-bank window crossfade: phase-locked 0.5 taps + zero Doppler warble
        if (!d.xf_active) {
            const float diff = d.target_win - d.win_a;
            if (resona_fabsf(diff) > d.win_a * 0.12f) {
                d.win_b = d.target_win;
                d.phi_b = d.phi_a;
                d.xf_pos = 0.0f;
                d.xf_active = true;
            } else {
                float step = diff;
                if (step > 0.005f) step = 0.005f;
                else if (step < -0.005f) step = -0.005f;
                d.win_a += step;
            }
        }

        float wet = process_dual_tap_bank(d, d.phi_a, d.win_a, ratio);
        if (d.xf_active) {
            const float wet_b = process_dual_tap_bank(d, d.phi_b, d.win_b, ratio);
            d.xf_pos += kWinXfadeStep;
            if (d.xf_pos >= 1.0f) {
                d.win_a = d.win_b;
                d.phi_a = d.phi_b;
                d.xf_pos = 0.0f;
                d.xf_active = false;
                wet = wet_b;
            } else {
                wet = (1.0f - d.xf_pos) * wet + d.xf_pos * wet_b;
            }
        }

        d.delay_write = (d.delay_write + 1u) & Dsp::kDelayMask;

        const float dry_eff = 1.0f + (d.dry_gain - 1.0f) * d.engage_fade;
        const float wet_eff = d.wet_gain * d.engage_fade;
        out[i] = clampf(dry_eff * x + wet_eff * wet, -8.0f, 8.0f);
    }
}
