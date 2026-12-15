/*******************************************************************************
 * ai_model.c — "CAI1" model parsing and inference (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "ai_model.h"

#include <math.h>
#include <string.h>

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

size_t ai_model_size(uint32_t n_in, uint32_t n_h1, uint32_t n_h2, uint32_t n_out)
{
    uint32_t last = (0U != n_h2) ? n_h2 : n_h1;
    size_t floats = (2U * n_in) + (n_h1 * n_in) + n_h1 + ((0U != n_h2) ? ((n_h2 * n_h1) + n_h2) : 0U) +
                    (n_out * last) + n_out;
    return AI_MODEL_HDR + (floats * 4U);
}

static void copy_text(char *dst, const uint8_t *src, size_t n)
{
    memcpy(dst, src, n);
    dst[n] = '\0';
}

const char *ai_model_parse(const uint8_t *blob, size_t len, int expect_src, uint32_t n_feats, ai_model_t *m)
{
    if ((NULL == blob) || (len < AI_MODEL_HDR) || (0 != memcmp(blob, "CAI1", 4))) {
        return "not a CAI1 model";
    }
    if (1U != rd16(&blob[4])) {
        return "unsupported model version";
    }
    if (0U != (((uintptr_t)blob) & 3U)) {
        return "model buffer not aligned";
    }
    memset(m, 0, sizeof(*m));
    m->src   = blob[6];
    m->n_out = blob[7];
    m->n_in  = rd16(&blob[8]);
    m->n_h1  = rd16(&blob[10]);
    m->n_h2  = rd16(&blob[12]);
    memcpy(&m->threshold, &blob[16], 4);
    if ((expect_src >= 0) && (m->src != (uint8_t)expect_src)) {
        return "model is for another sensor";
    }
    if ((m->n_out < 2U) || (m->n_out > AI_LABELS_MAX)) {
        return "labels: 2..8";
    }
    if ((0U != n_feats) && (m->n_in != n_feats)) {
        return "input size does not match this firmware's features";
    }
    if ((0U == m->n_h1) || (m->n_h1 > AI_HIDDEN_MAX) || (m->n_h2 > AI_HIDDEN_MAX)) {
        return "hidden layer size 1..128";
    }
    if (!(m->threshold >= 0.0f) || (m->threshold > 1.0f)) {     /* also NaN */
        return "threshold 0..1";
    }
    if (ai_model_size(m->n_in, m->n_h1, m->n_h2, m->n_out) != len) {
        return "file size does not match the header";
    }
    copy_text(m->name, &blob[20], AI_NAME_LEN);
    for (uint32_t i = 0U; i < AI_LABELS_MAX; i++) {
        copy_text(m->labels[i], &blob[48U + (i * AI_LABEL_LEN)], AI_LABEL_LEN - 1U);
    }
    const float *f = (const float *)(const void *)&blob[AI_MODEL_HDR];
    m->mean  = f; f += m->n_in;
    m->scale = f; f += m->n_in;
    m->w1    = f; f += (size_t)m->n_h1 * m->n_in;
    m->b1    = f; f += m->n_h1;
    uint32_t last = m->n_h1;
    if (0U != m->n_h2) {
        m->w2 = f; f += (size_t)m->n_h2 * m->n_h1;
        m->b2 = f; f += m->n_h2;
        last = m->n_h2;
    }
    m->wo = f; f += (size_t)m->n_out * last;
    m->bo = f;
    /* reject NaN / Inf anywhere: one bad weight makes every answer NaN */
    const float *all = (const float *)(const void *)&blob[AI_MODEL_HDR];
    size_t nf = (len - AI_MODEL_HDR) / 4U;
    for (size_t i = 0U; i < nf; i++) {
        if (!isfinite(all[i])) {
            return "model contains NaN/Inf";
        }
    }
    return NULL;
}

static void dense(const float *w, const float *b, const float *x, uint32_t n_in, uint32_t n_out,
                  float *y, bool relu)
{
    for (uint32_t o = 0U; o < n_out; o++) {
        const float *row = &w[(size_t)o * n_in];
        float s = b[o];
        for (uint32_t i = 0U; i < n_in; i++) {
            s += row[i] * x[i];
        }
        y[o] = (relu && (s < 0.0f)) ? 0.0f : s;
    }
}

void ai_model_run(const ai_model_t *m, const float *x, float *prob, float *scratch)
{
    float *h1 = scratch;
    float *h2 = &scratch[AI_HIDDEN_MAX];
    /* first layer with the normalisation folded in: w * ((x - mean) * scale) */
    for (uint32_t o = 0U; o < m->n_h1; o++) {
        const float *row = &m->w1[(size_t)o * m->n_in];
        float s = m->b1[o];
        for (uint32_t i = 0U; i < m->n_in; i++) {
            s += row[i] * ((x[i] - m->mean[i]) * m->scale[i]);
        }
        h1[o] = (s < 0.0f) ? 0.0f : s;
    }
    const float *last = h1;
    uint32_t n_last = m->n_h1;
    if (0U != m->n_h2) {
        dense(m->w2, m->b2, h1, m->n_h1, m->n_h2, h2, true);
        last = h2;
        n_last = m->n_h2;
    }
    dense(m->wo, m->bo, last, n_last, m->n_out, prob, false);
    float mx = prob[0];
    for (uint32_t o = 1U; o < m->n_out; o++) {
        mx = (prob[o] > mx) ? prob[o] : mx;
    }
    float sum = 0.0f;
    for (uint32_t o = 0U; o < m->n_out; o++) {
        prob[o] = expf(prob[o] - mx);
        sum += prob[o];
    }
    for (uint32_t o = 0U; o < m->n_out; o++) {
        prob[o] /= sum;
    }
}
