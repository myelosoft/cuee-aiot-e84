/* Host build of the board's AI maths: features and CAI1 inference.
 *   ai_host feat <motion|sound|radar> raw.bin out.f32
 *   ai_host run  model.cai raw.bin            -> prints probabilities
 * Used by ai_parity.sh to compare with the browser (JS) and Python versions. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ai_dsp.h"
#include "ai_model.h"

static void *slurp(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) { perror(p); exit(2); }
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    void *b = aligned_alloc(16, (*n + 15) & ~15UL);
    if (fread(b, 1, *n, f) != *n) { exit(2); }
    fclose(f);
    return b;
}

static int src_of(const char *s)
{
    return !strcmp(s, "motion") ? AI_SRC_MOTION : !strcmp(s, "sound") ? AI_SRC_SOUND : AI_SRC_RADAR;
}

static void feats(int src, const void *raw, float *out)
{
    if (src == AI_SRC_MOTION) ai_motion_features(raw, out);
    else if (src == AI_SRC_SOUND) ai_sound_features(raw, out);
    else ai_radar_features(raw, out);
}

int main(int argc, char **argv)
{
    ai_dsp_init();
    static float out[AI_FEATS_MAX];
    if (argc == 5 && !strcmp(argv[1], "feat")) {
        size_t n;
        int src = src_of(argv[2]);
        void *raw = slurp(argv[3], &n);
        if (n != ai_src_raw_bytes((uint32_t)src)) { fprintf(stderr, "bad size\n"); return 2; }
        feats(src, raw, out);
        FILE *f = fopen(argv[4], "wb");
        fwrite(out, 4, ai_src_feats((uint32_t)src), f);
        fclose(f);
        return 0;
    }
    if (argc == 4 && !strcmp(argv[1], "run")) {
        size_t mn, rn;
        uint8_t *blob = slurp(argv[2], &mn);
        void *raw = slurp(argv[3], &rn);
        ai_model_t m;
        const char *why = ai_model_parse(blob, mn, -1, 0, &m);
        if (why) { printf("ERR %s\n", why); return 1; }
        why = ai_model_parse(blob, mn, m.src, ai_src_feats(m.src), &m);
        if (why) { printf("ERR %s\n", why); return 1; }
        feats(m.src, raw, out);
        float p[AI_LABELS_MAX], scratch[2 * AI_HIDDEN_MAX];
        ai_model_run(&m, out, p, scratch);
        for (unsigned i = 0; i < m.n_out; i++) printf("%s%.6f", i ? " " : "", p[i]);
        printf("\n");
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "check")) {          /* parse only */
        size_t mn;
        uint8_t *blob = slurp(argv[2], &mn);
        ai_model_t m;
        const char *why = ai_model_parse(blob, mn, -1, 0, &m);
        printf("%s\n", why ? why : "ok");
        return why ? 1 : 0;
    }
    fprintf(stderr, "usage: ai_host feat <src> raw out | run model raw | check model\n");
    return 2;
}
