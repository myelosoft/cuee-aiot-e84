/*******************************************************************************
 * ai_dsp.c — feature extraction for the on-board AI (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Keep in step with proj_cm33_ns/web/ai_studio.js and tools/ai/cuee_ai.py
 * (see ai_dsp.h). Every formula is written out plainly on purpose so the three
 * versions are easy to compare line by line.
 ******************************************************************************/
#include "ai_dsp.h"

#include <math.h>
#include <string.h>

/*----------------------------------------------------------------------------*/
uint32_t ai_src_feats(uint32_t src)
{
    return (AI_SRC_MOTION == src) ? AI_MOTION_FEATS : (AI_SRC_SOUND == src) ? AI_SOUND_FEATS :
           (AI_SRC_RADAR == src) ? AI_RADAR_FEATS : 0U;
}

uint32_t ai_src_raw_bytes(uint32_t src)
{
    return (AI_SRC_MOTION == src) ? (AI_MOTION_N * AI_MOTION_AXES * 4U) :
           (AI_SRC_SOUND == src) ? (AI_SOUND_N * 2U) :
           (AI_SRC_RADAR == src) ? (AI_RADAR_STEPS * AI_RADAR_BINS * 4U) : 0U;
}

uint32_t ai_src_window_ms(uint32_t src)
{
    return (AI_SRC_MOTION == src) ? 2000U : 1000U;
}

const char *ai_src_name(uint32_t src)
{
    static const char *const n[AI_SRC_COUNT] = { "motion", "sound", "radar" };
    return (src < AI_SRC_COUNT) ? n[src] : "?";
}

/*----------------------------------------------------------------------------*
 * tables: exp(-j 2 pi k / 1024) and periodic Hann windows
 *----------------------------------------------------------------------------*/
static float s_cos[512], s_sin[512];
static float s_hann1024[AI_SOUND_FFT];
static float s_hann128[AI_RADAR_CHIRP];
static bool  s_init;

void ai_dsp_init(void)
{
    if (s_init) {
        return;
    }
    const double tau = 6.28318530717958647692;
    for (uint32_t k = 0U; k < 512U; k++) {
        s_cos[k] = (float)cos(tau * (double)k / 1024.0);
        s_sin[k] = (float)sin(tau * (double)k / 1024.0);
    }
    for (uint32_t i = 0U; i < AI_SOUND_FFT; i++) {
        s_hann1024[i] = (float)(0.5 - (0.5 * cos(tau * (double)i / (double)AI_SOUND_FFT)));
    }
    for (uint32_t i = 0U; i < AI_RADAR_CHIRP; i++) {
        s_hann128[i] = (float)(0.5 - (0.5 * cos(tau * (double)i / (double)AI_RADAR_CHIRP)));
    }
    s_init = true;
}

/* In-place complex FFT, n = power of two <= 1024. */
static void fft(float *re, float *im, uint32_t n)
{
    for (uint32_t i = 1U, j = 0U; i < n; i++) {            /* bit reversal */
        uint32_t bit = n >> 1;
        for (; 0U != (j & bit); bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (uint32_t m = 2U; m <= n; m <<= 1) {
        uint32_t half = m >> 1;
        uint32_t step = 1024U / m;
        for (uint32_t k = 0U; k < half; k++) {
            float wr = s_cos[k * step];
            float wi = -s_sin[k * step];
            for (uint32_t i = k; i < n; i += m) {
                uint32_t l = i + half;
                float tr = (wr * re[l]) - (wi * im[l]);
                float ti = (wr * im[l]) + (wi * re[l]);
                re[l] = re[i] - tr;
                im[l] = im[i] - ti;
                re[i] += tr;
                im[i] += ti;
            }
        }
    }
}

/*----------------------------------------------------------------------------*
 * motion: per axis mean, std, min, max, mean |step|, zero-crossing rate,
 *         and DFT magnitude at k = 1..10 (0.5..5 Hz) of the mean-removed axis
 *----------------------------------------------------------------------------*/
void ai_motion_features(const float in[AI_MOTION_N * AI_MOTION_AXES], float out[AI_MOTION_FEATS])
{
    const uint32_t n = AI_MOTION_N;
    float *o = out;
    for (uint32_t a = 0U; a < AI_MOTION_AXES; a++) {
        float mean = 0.0f, mn = in[a], mx = in[a];
        for (uint32_t i = 0U; i < n; i++) {
            float x = in[(i * AI_MOTION_AXES) + a];
            mean += x;
            mn = (x < mn) ? x : mn;
            mx = (x > mx) ? x : mx;
        }
        mean /= (float)n;
        float var = 0.0f, step = 0.0f;
        uint32_t zc = 0U;
        for (uint32_t i = 0U; i < n; i++) {
            float d = in[(i * AI_MOTION_AXES) + a] - mean;
            var += d * d;
            if (i > 0U) {
                float p = in[((i - 1U) * AI_MOTION_AXES) + a];
                float s = in[(i * AI_MOTION_AXES) + a] - p;
                step += (s < 0.0f) ? -s : s;
                if (((p - mean) < 0.0f) != (d < 0.0f)) {
                    zc++;
                }
            }
        }
        *o++ = mean;
        *o++ = sqrtf(var / (float)n);
        *o++ = mn;
        *o++ = mx;
        *o++ = step / (float)(n - 1U);
        *o++ = (float)zc / (float)n;
        for (uint32_t k = 1U; k <= AI_MOTION_DFT_K; k++) {
            float sr = 0.0f, si = 0.0f;
            for (uint32_t i = 0U; i < n; i++) {
                float d = in[(i * AI_MOTION_AXES) + a] - mean;
                float ang = 6.28318530717958647692f * (float)((k * i) % n) / (float)n;
                sr += d * cosf(ang);
                si -= d * sinf(ang);
            }
            *o++ = sqrtf((sr * sr) + (si * si)) / (float)n;
        }
    }
}

/*----------------------------------------------------------------------------*
 * sound: 15 frames of 1024 samples (no overlap), DC removed, Hann, power
 *        spectrum, 24 triangular mel bands 50..8000 Hz, natural log
 *----------------------------------------------------------------------------*/
static float hz_to_mel(float f)
{
    return 2595.0f * log10f(1.0f + (f / 700.0f));
}

static float mel_to_hz(float m)
{
    return 700.0f * (powf(10.0f, m / 2595.0f) - 1.0f);
}

void ai_sound_features(const int16_t in[AI_SOUND_N], float out[AI_SOUND_FEATS])
{
    static float re[AI_SOUND_FFT], im[AI_SOUND_FFT];
    float edge[AI_SOUND_MELS + 2U];
    float lo = hz_to_mel(AI_SOUND_FMIN), hi = hz_to_mel(AI_SOUND_FMAX);
    for (uint32_t i = 0U; i < (AI_SOUND_MELS + 2U); i++) {
        edge[i] = mel_to_hz(lo + (((hi - lo) * (float)i) / (float)(AI_SOUND_MELS + 1U)));
    }
    const float bin_hz = (float)AI_SOUND_RATE_HZ / (float)AI_SOUND_FFT;     /* 15.625 */

    for (uint32_t f = 0U; f < AI_SOUND_FRAMES; f++) {
        const int16_t *s = &in[f * AI_SOUND_FFT];
        float mean = 0.0f;
        for (uint32_t i = 0U; i < AI_SOUND_FFT; i++) {
            mean += (float)s[i] / 32768.0f;
        }
        mean /= (float)AI_SOUND_FFT;
        for (uint32_t i = 0U; i < AI_SOUND_FFT; i++) {
            re[i] = (((float)s[i] / 32768.0f) - mean) * s_hann1024[i];
            im[i] = 0.0f;
        }
        fft(re, im, AI_SOUND_FFT);
        for (uint32_t b = 0U; b < AI_SOUND_MELS; b++) {
            float l = edge[b], c = edge[b + 1U], r = edge[b + 2U];
            float e = 0.0f;
            for (uint32_t k = 0U; k <= (AI_SOUND_FFT / 2U); k++) {
                float hz = (float)k * bin_hz;
                float w = 0.0f;
                if ((hz > l) && (hz < c)) {
                    w = (hz - l) / (c - l);
                } else if ((hz >= c) && (hz < r)) {
                    w = (r - hz) / (r - c);
                }
                if (w > 0.0f) {
                    e += w * ((re[k] * re[k]) + (im[k] * im[k]));
                }
            }
            out[(f * AI_SOUND_MELS) + b] = logf(e + 1e-6f);
        }
    }
    for (uint32_t b = 0U; b < AI_SOUND_MELS; b++) {
        float sum = 0.0f, mx = out[b];
        for (uint32_t f = 0U; f < AI_SOUND_FRAMES; f++) {
            float v = out[(f * AI_SOUND_MELS) + b];
            sum += v;
            mx = (v > mx) ? v : mx;
        }
        out[(AI_SOUND_FRAMES * AI_SOUND_MELS) + b] = sum / (float)AI_SOUND_FRAMES;
        out[((AI_SOUND_FRAMES + 1U) * AI_SOUND_MELS) + b] = mx;
    }
}

/*----------------------------------------------------------------------------*
 * radar
 *----------------------------------------------------------------------------*/
bool ai_radar_chirp(ai_radar_prof_t *st, const uint16_t chirp[AI_RADAR_CHIRP], float out[AI_RADAR_BINS])
{
    float re[AI_RADAR_CHIRP], im[AI_RADAR_CHIRP];
    float mean = 0.0f;
    for (uint32_t i = 0U; i < AI_RADAR_CHIRP; i++) {
        mean += (float)chirp[i];
    }
    mean /= (float)AI_RADAR_CHIRP;
    for (uint32_t i = 0U; i < AI_RADAR_CHIRP; i++) {
        re[i] = ((float)chirp[i] - mean) * s_hann128[i];
        im[i] = 0.0f;
    }
    fft(re, im, AI_RADAR_CHIRP);
    for (uint32_t k = 0U; k < AI_RADAR_BINS; k++) {
        st->acc[k] += sqrtf((re[k + 1U] * re[k + 1U]) + (im[k + 1U] * im[k + 1U]));
    }
    if (++st->n < AI_RADAR_AVG) {
        return false;
    }
    for (uint32_t k = 0U; k < AI_RADAR_BINS; k++) {
        out[k] = st->acc[k] / (float)AI_RADAR_AVG;
        st->acc[k] = 0.0f;
    }
    st->n = 0U;
    return true;
}

/* 20 steps x 16 bin-pairs of ln(1 + |change since the previous step|),
 * then 16 x ln(1 + mean level) */
void ai_radar_features(const float in[AI_RADAR_STEPS * AI_RADAR_BINS], float out[AI_RADAR_FEATS])
{
    float mean[AI_RADAR_GROUP];
    memset(mean, 0, sizeof(mean));
    for (uint32_t t = 0U; t < AI_RADAR_STEPS; t++) {
        uint32_t tp = (t > 0U) ? (t - 1U) : 0U;
        for (uint32_t b = 0U; b < AI_RADAR_GROUP; b++) {
            float q = in[(t * AI_RADAR_BINS) + (2U * b)] + in[(t * AI_RADAR_BINS) + (2U * b) + 1U];
            float p = in[(tp * AI_RADAR_BINS) + (2U * b)] + in[(tp * AI_RADAR_BINS) + (2U * b) + 1U];
            float d = q - p;
            out[(t * AI_RADAR_GROUP) + b] = logf(1.0f + ((d < 0.0f) ? -d : d));
            mean[b] += q;
        }
    }
    for (uint32_t b = 0U; b < AI_RADAR_GROUP; b++) {
        out[(AI_RADAR_STEPS * AI_RADAR_GROUP) + b] = logf(1.0f + (mean[b] / (float)AI_RADAR_STEPS));
    }
}
