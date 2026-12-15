/*******************************************************************************
 * ai_model.h — the "CAI1" model file and its inference (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * A small dense network: normalise -> [dense + ReLU] x 1..2 -> dense -> softmax.
 * Trained in the browser (AI Studio) or with tools/ai/cuee_ai.py, uploaded to
 * the board over the web, kept on the flash. All numbers little-endian.
 *
 *   offset  size
 *   0       4    "CAI1"
 *   4       2    version (1)
 *   6       1    source (0 motion, 1 sound, 2 radar)
 *   7       1    number of labels (2..8)
 *   8       2    n_in   (must equal the feature count of the source)
 *   10      2    n_h1   (1..128)
 *   12      2    n_h2   (0 = no second hidden layer, else 1..128)
 *   14      2    reserved (0)
 *   16      4    float threshold: below this the result is "?" (0..1)
 *   20      28   model name, UTF-8, NUL padded
 *   48      8x24 label names, UTF-8, NUL padded (at most 23 bytes used)
 *   240     ...  float32: mean[n_in], scale[n_in]      x' = (x - mean) * scale
 *                W1[n_h1][n_in], b1[n_h1],
 *                (W2[n_h2][n_h1], b2[n_h2]),
 *                Wo[n_labels][last], bo[n_labels]
 ******************************************************************************/
#ifndef AI_MODEL_H
#define AI_MODEL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AI_MODEL_HDR        (240U)
#define AI_LABELS_MAX       (8U)
#define AI_LABEL_LEN        (24U)
#define AI_NAME_LEN         (28U)
#define AI_HIDDEN_MAX       (128U)
#define AI_MODEL_MAX_BYTES  (128U * 1024U)

typedef struct {
    uint8_t  src;
    uint8_t  n_out;
    uint16_t n_in, n_h1, n_h2;
    float    threshold;
    char     name[AI_NAME_LEN + 1U];
    char     labels[AI_LABELS_MAX][AI_LABEL_LEN + 1U];
    const float *mean, *scale, *w1, *b1, *w2, *b2, *wo, *bo;   /* into the blob */
} ai_model_t;

/* Checks a blob and fills *m with pointers into it (the blob must stay alive).
 * Returns NULL if fine, else a short reason. expect_src < 0: any source. */
const char *ai_model_parse(const uint8_t *blob, size_t len, int expect_src, uint32_t n_feats, ai_model_t *m);

/* Bytes a model with these sizes takes (for writers and checks) */
size_t ai_model_size(uint32_t n_in, uint32_t n_h1, uint32_t n_h2, uint32_t n_out);

/* x[n_in] in, prob[n_out] out. scratch must hold 2 * AI_HIDDEN_MAX floats. */
void ai_model_run(const ai_model_t *m, const float *x, float *prob, float *scratch);

#ifdef __cplusplus
}
#endif

#endif /* AI_MODEL_H */
