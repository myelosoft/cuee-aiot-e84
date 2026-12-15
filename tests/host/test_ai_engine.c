/* PC test of the CM55 AI engine: rings, capture, model load, inference.
 *   bash tests/host/run.sh   (built and run there) */
#include "../../proj_cm55/ai/ai_engine.c"
#include <assert.h>

dwt_mock_t g_dwt;
uint32_t SystemCoreClock = 400000000U;
unsigned char g_shm[32768] __attribute__((aligned(8)));
unsigned char g_prev[2 * 160 * 120 * 2];
unsigned char g_xbuf[0x20000] __attribute__((aligned(8)));
TickType_t g_ticks;
void (*g_delay_hook)(void);

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static void step(uint32_t ms) { for (uint32_t i = 0; i < ms / 50U; i++) { g_ticks += 50; g_dwt.CYCCNT += 1000; ai_step(); } }
static void cmd(uint16_t id, uint16_t a0, int32_t a1) { app_cmd_t c = { id, a0, a1, "" }; ai_command(&c); }
static shm_ai_t pub(void) { shm_ai_t a; shm_read(&app_shm()->ai, &a, sizeof(a)); return a; }

/* a tiny model: 2 labels, hidden 4, decides by the sign of feature 0 (motion mean ax) */
static size_t make_model(uint8_t *b, uint8_t src, uint32_t n_in)
{
    size_t len = ai_model_size(n_in, 4, 0, 2);
    memset(b, 0, len);
    memcpy(b, "CAI1", 4); b[4] = 1; b[6] = src; b[7] = 2;
    b[8] = n_in & 255; b[9] = n_in >> 8; b[10] = 4;
    float thr = 0.6f; memcpy(&b[16], &thr, 4);
    strcpy((char *)&b[20], "test"); strcpy((char *)&b[48], "neg"); strcpy((char *)&b[72], "pos");
    float *f = (float *)(b + AI_MODEL_HDR);
    float *mean = f, *scale = f + n_in, *w1 = scale + n_in, *b1 = w1 + 4 * n_in, *wo = b1 + 4, *bo = wo + 8;
    for (uint32_t i = 0; i < n_in; i++) { mean[i] = 0; scale[i] = 1; }
    w1[0] = 1; w1[n_in] = -1;                 /* h0 = relu(x0), h1 = relu(-x0) */
    wo[0] = -5; wo[1] = 5; wo[4] = 5; wo[5] = -5;   /* out0 = 5*h1-5*h0 ; out1 = 5*h0-5*h1 */
    (void)bo;
    return len;
}

int main(void)
{
    app_shm()->magic = APP_SHARED_MAGIC;
    CHECK(ai_start());
    s_pub.alive = 1;

    /* sound ring: feed a ramp, capture the next full second */
    int16_t blk[1024];
    uint32_t v = 0;
    for (int k = 0; k < 20; k++) { for (int i = 0; i < 1024; i++) blk[i] = (int16_t)(v++ & 0x7FFF); ai_feed_audio(blk, 1024); }
    uint32_t done0 = pub().xb_done;
    cmd(CMD_AI_CAPTURE, AI_SRC_SOUND, 0);
    step(50);
    CHECK(pub().xb_done == done0);            /* waits for a fresh window */
    for (int k = 0; k < 16; k++) { for (int i = 0; i < 1024; i++) blk[i] = (int16_t)(v++ & 0x7FFF); ai_feed_audio(blk, 1024); }
    step(50);
    shm_ai_t a = pub();
    CHECK(a.xb_done == done0 + 1 && a.xb_status == 0 && a.xb_len == 32000);
    const int16_t *w = (const int16_t *)(const void *)ai_xbuf();
    bool ramp = true;
    for (int i = 1; i < 16000; i++) ramp &= (uint16_t)(w[i] - w[i - 1]) == 1 || (w[i - 1] == 0x7FFF && w[i] == 0);
    CHECK(ramp && (uint32_t)w[15999] == ((v - 1) & 0x7FFF));   /* the newest second, in order */

    /* motion from the shm IMU ring (CM33 side) */
    shm_imu_ring_t *r = &app_shm()->imu;
    for (int i = 0; i < 60; i++) { for (int k = 0; k < 6; k++) r->s[r->count % AI_IMU_RING_LEN][k] = (float)(r->count * 10 + k); r->count++; if (i % 3 == 2) step(50); }
    cmd(CMD_AI_CAPTURE, AI_SRC_MOTION, 0);
    for (int i = 0; i < 120; i++) { for (int k = 0; k < 6; k++) r->s[r->count % AI_IMU_RING_LEN][k] = (float)(r->count * 10 + k); r->count++; if (i % 3 == 2) step(50); }
    a = pub();
    const float *m = (const float *)(const void *)ai_xbuf();
    CHECK(a.xb_status == 0 && a.xb_len == 2400);
    bool seq = true;
    for (int i = 1; i < 100; i++) seq &= (m[i * 6] - m[(i - 1) * 6] == 10.0f) && (m[i * 6 + 5] == m[i * 6] + 5);
    CHECK(seq);

    /* motion: CM33 was late (more than the ring holds) -> skips ahead, keeps going */
    for (int i = 0; i < 200; i++) { r->s[r->count % AI_IMU_RING_LEN][0] = 1; r->count++; }
    step(50);
    CHECK(s_imu_seen == r->count);

    /* radar: 10 chirps -> 1 profile */
    uint16_t ch[128];
    for (int i = 0; i < 128; i++) ch[i] = (uint16_t)(2048 + 500 * ((i / 8) % 2));
    uint32_t rc = s_rad_count;
    for (int i = 0; i < 250; i++) ai_feed_radar(ch, 128);
    CHECK(s_rad_count == rc + 25);
    ai_feed_radar(ch, 64);                     /* wrong size: ignored */
    CHECK(s_rad_count == rc + 25);

    /* capture times out when a sensor stops */
    cmd(CMD_AI_CAPTURE, AI_SRC_RADAR, 0);
    done0 = pub().xb_done;
    step(3000);
    a = pub();
    CHECK(a.xb_done == done0 + 1 && a.xb_status < 0 && strstr(a.xb_msg, "no data"));

    /* load a model through the exchange buffer, run it */
    size_t len = make_model(ai_xbuf(), AI_SRC_MOTION, AI_MOTION_FEATS);
    cmd(CMD_AI_LOAD, AI_SRC_MOTION, (int32_t)len);
    step(50);
    a = pub();
    CHECK(a.xb_status == 0 && a.src[0].loaded && a.src[0].n_labels == 2 && !strcmp(a.src[0].labels[1], "pos") && a.src[0].threshold == 60);
    /* positive ax for 2 s -> "pos" */
    for (int i = 0; i < 150; i++) { float *s = r->s[r->count % AI_IMU_RING_LEN]; memset(s, 0, 24); s[0] = 3.0f; r->count++; if (i % 3 == 2) step(50); }
    step(600);
    a = pub();
    CHECK(a.src[0].data_ok && a.src[0].runs > 0 && a.src[0].top == 1 && a.src[0].score >= 99);
    for (int i = 0; i < 150; i++) { float *s = r->s[r->count % AI_IMU_RING_LEN]; memset(s, 0, 24); s[0] = -3.0f; r->count++; if (i % 3 == 2) step(50); }
    step(600);
    a = pub();
    CHECK(a.src[0].top == 0);
    /* a threshold above what it can reach -> "?" (-1) */
    cmd(CMD_AI_THRESH, AI_SRC_MOTION, 100);
    for (int i = 0; i < 150; i++) { float *s = r->s[r->count % AI_IMU_RING_LEN]; memset(s, 0, 24); s[0] = -0.05f; r->count++; if (i % 3 == 2) step(50); }
    step(600);
    a = pub();
    CHECK(a.src[0].threshold == 100 && a.src[0].top == -1);
    /* wrong sensor / garbage are refused, the running model stays */
    len = make_model(ai_xbuf(), AI_SRC_SOUND, AI_SOUND_FEATS);
    cmd(CMD_AI_LOAD, AI_SRC_MOTION, (int32_t)len);
    step(50);
    a = pub();
    CHECK(a.xb_status < 0 && strstr(a.xb_msg, "another sensor") && a.src[0].loaded);
    memcpy(ai_xbuf(), "NOPE", 4);
    cmd(CMD_AI_LOAD, AI_SRC_SOUND, 400);
    step(50);
    CHECK(pub().xb_status < 0 && !pub().src[1].loaded);
    cmd(CMD_AI_UNLOAD, AI_SRC_MOTION, 0);
    step(50);
    CHECK(!pub().src[0].loaded);

    printf("ai engine: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
