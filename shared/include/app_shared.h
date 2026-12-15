/*******************************************************************************
 * app_shared.h — CM33_NS <-> CM55 shared-memory contract
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * One fixed block of SOCMEM that both cores see at the same address:
 *
 *   0x262FC000 .. 0x2633BFFF   m33_m55_shared (256 KB)
 *     CM55: MPU region 2 maps it NON-cacheable (BSP cycfg_system.c), so no
 *           cache maintenance is needed on either side.
 *     CM55's linker script reserves the whole region (.reserved_socmem), and
 *     CM33's linker script only places .cy_shared_socmem at its START, so the
 *     last 32 KB used here is never allocated by either toolchain.
 *
 * Rules
 *   - CM33 clears the block and writes `magic` BEFORE it releases CM55.
 *   - Every data block has exactly ONE writer core and ONE writer task, and is
 *     protected by a sequence lock (seq odd while writing). Readers copy the
 *     block and retry if seq changed (see SHM_READ()).
 *   - Commands travel through two single-producer / single-consumer rings.
 *     The producer core serialises its own tasks with a local mutex.
 *
 * Bump APP_SHARED_VERSION whenever a struct below changes; each core refuses
 * a block whose version differs from what it was built with.
 ******************************************************************************/
#ifndef APP_SHARED_H
#define APP_SHARED_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#ifndef APP_SHARED_HOST_TEST
#include "cy_device_headers.h"      /* __DMB(), core intrinsics */
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*----------------------------------------------------------------------------*/
#ifndef APP_SHARED_ADDR   /* overridable for host-side unit tests */
#define APP_SHARED_ADDR        (0x262FC000UL + 0x00038000UL)  /* last 32 KB */
#endif
#define APP_SHARED_MAX_SIZE    (0x00008000UL)
#define APP_SHARED_MAGIC       (0x45455543UL)                 /* "CUEE" */
#define APP_SHARED_VERSION     (8UL)

#define APP_FW_NAME            "AIoT PSoC Edge E84 by NKR ESID CUEE"
#define APP_FW_VERSION         "1.5.0"

/*------------------------------- validity bits ------------------------------*/
/* cm33 sensors */
#define V33_BMI270             (1UL << 0)
#define V33_BMM350             (1UL << 1)
#define V33_DPS368             (1UL << 2)
#define V33_SHT40              (1UL << 3)
#define V33_POTS               (1UL << 4)
#define V33_BUTTONS            (1UL << 5)
/* cm55 sensors */
#define V55_CAPSENSE           (1UL << 0)
#define V55_RADAR              (1UL << 1)
#define V55_MIC                (1UL << 2)
#define V55_TOUCH              (1UL << 3)
#define V55_RGB_MATRIX         (1UL << 4)
#define V55_DISPLAY            (1UL << 5)
#define V55_CAMERA             (1UL << 6)
#define V55_NPU                (1UL << 7)

/*-------------------------------- data blocks -------------------------------*/
typedef struct {
    volatile uint32_t seq;
    uint32_t uptime_ms;
    uint32_t valid;              /* V33_* */
    uint32_t sample_count;
    /* BMI270 — m/s^2, deg/s, degC */
    float    acc[3];
    float    gyr[3];
    float    imu_temp_c;
    float    pitch_deg;
    float    roll_deg;
    /* BMM350 — uT, degrees (0 = N) */
    float    mag[3];
    float    heading_deg;
    uint8_t  mag_cal_valid;
    uint8_t  _pad0[3];
    /* DPS368 */
    float    pressure_hpa;
    float    baro_temp_c;
    float    altitude_m;
    /* SHT40 */
    float    temp_c;
    float    humidity_pct;
    /* QWA309 base board: VR1..VR4 (printed order), 0..4095 = 0..1800 mV */
    uint16_t pot_raw[4];
    /* push buttons SW5 (P17.7), SW6 (P17.5): 1 = pressed */
    uint8_t  btn_sw5;
    uint8_t  btn_sw6;
    /* user LEDs as driven by CM33: 1 = on */
    uint8_t  led[2];
    /* 1 = camera powered (P17.7 = CAM_PWDN driven low). SW5 shares that pin,
     * so btn_sw5 reads 0 while the camera is on. */
    uint8_t  cam_power;
    uint8_t  _pad1[3];
    /* CPU / heap */
    uint32_t heap_free;
    uint32_t heap_min_free;
} shm_cm33_sensors_t;

typedef struct {
    volatile uint32_t seq;
    uint32_t uptime_ms;
    uint32_t valid;              /* V55_* */
    /* CapSense controller (PSoC 4000T @ 0x08 on P17.0/P17.1) */
    uint8_t  caps_btn0;
    uint8_t  caps_btn1;
    uint8_t  caps_slider;        /* 0..100, 0 while untouched */
    uint8_t  caps_proto;         /* 0 = legacy frame, 0x0D/0x0E = snapshot */
    uint8_t  caps_switches;      /* bit0 SW1, bit1 SW2, bit2 SW3, bit3 SW4 */
    uint8_t  caps_slider_touched;
    uint8_t  _pad0[2];
    /* BGT60TR13C radar */
    float    radar_energy;
    float    radar_motion;       /* smoothed frame-to-frame energy delta */
    uint8_t  radar_presence;
    uint8_t  _pad1[3];
    uint32_t radar_frames;
    /* PDM microphone */
    float    mic_dbfs;           /* RMS level, dB full scale (-90..0) */
    float    mic_peak_dbfs;
    /* touch + UI */
    uint8_t  touch_pressed;
    uint8_t  ui_page;
    uint8_t  rgb_mode;
    uint8_t  rgb_color;
    uint16_t touch_x;
    uint16_t touch_y;
    uint32_t ui_fps;
} shm_cm55_sensors_t;

/* Network state, written by CM33 net_manager only */
#define NET_STATE_OFF          (0U)
#define NET_STATE_INIT         (1U)
#define NET_STATE_CONNECTING   (2U)
#define NET_STATE_CONNECTED    (3U)
#define NET_STATE_AP_ONLY      (4U)    /* no STA link, SoftAP up for setup */
#define NET_STATE_ERROR        (5U)

typedef struct {
    volatile uint32_t seq;
    uint8_t  state;              /* NET_STATE_* */
    uint8_t  ap_active;          /* SoftAP running */
    uint8_t  ap_clients;
    int8_t   rssi;
    uint8_t  channel;
    uint8_t  _pad0[3];
    char     sta_ssid[33];
    char     sta_ip[16];
    char     ap_ssid[33];
    char     ap_ip[16];
    char     ap_pass[24];        /* shown on the LCD so people can join the setup AP */
    char     mac[18];
    char     last_error[48];
    uint32_t http_requests;
    uint32_t connect_attempts;
} shm_net_t;

#define SHM_WIFI_SCAN_MAX      (16U)
typedef struct {
    char     ssid[33];
    int8_t   rssi;
    uint8_t  channel;
    uint8_t  secure;             /* 0 = open */
} shm_wifi_ap_t;

typedef struct {
    volatile uint32_t seq;
    uint32_t scan_id;            /* increments on every completed scan */
    uint8_t  busy;
    uint8_t  count;
    uint8_t  _pad[2];
    shm_wifi_ap_t ap[SHM_WIFI_SCAN_MAX];
} shm_wifi_scan_t;

/* Join request from the LCD (CM55 writes, CM33 consumes on CMD_WIFI_JOIN) */
typedef struct {
    volatile uint32_t seq;
    char     ssid[33];
    char     password[65];
} shm_wifi_join_t;

/*----------------------------------- MQTT -----------------------------------*/
/* Written by the CM33 MQTT task only. */
#define MQTT_STATE_OFF         (0U)    /* disabled in the configuration        */
#define MQTT_STATE_WAIT_NET    (1U)    /* enabled, waiting for a router link    */
#define MQTT_STATE_CONNECTING  (2U)
#define MQTT_STATE_CONNECTED   (3U)
#define MQTT_STATE_RETRY       (4U)    /* last attempt failed, waiting to retry */

typedef struct {
    volatile uint32_t seq;
    uint8_t  state;              /* MQTT_STATE_* */
    uint8_t  enabled;
    uint8_t  tls;                /* 0 plain, 1 TLS verified, 2 TLS not verified */
    uint8_t  ha;                 /* Home Assistant discovery on */
    uint16_t port;
    uint16_t interval_s;         /* telemetry period */
    char     host[64];
    char     base[64];           /* topic prefix, e.g. cuee/e84-1a2b */
    char     client_id[48];
    char     last_error[64];
    uint32_t tx_msgs;
    uint32_t rx_msgs;
    uint32_t connects;           /* successful connections since boot */
    uint32_t connected_ms;       /* uptime when the current session began */
} shm_mqtt_t;

/*---------------------------------- vision ----------------------------------*/
/* Camera + NPU inference, written by the CM55 vision task only. Boxes are in
 * camera pixels (VIS_CAM_W x VIS_CAM_H). */
#define VIS_CAM_W              (320U)
#define VIS_CAM_H              (240U)

#define VIS_STATE_OFF          (0U)    /* stopped, camera powered down         */
#define VIS_STATE_STARTING     (1U)    /* powering / configuring the camera    */
#define VIS_STATE_RUNNING      (2U)
#define VIS_STATE_NO_CAMERA    (3U)    /* OV7675 did not answer / no frames    */
#define VIS_STATE_ERROR        (4U)    /* NPU / model / memory problem         */

#define VIS_MODE_CLASSIFY      (0U)
#define VIS_MODE_DETECT        (1U)

/* CMD_VIS_OPTS bits */
#define VIS_OPT_SWAP_BYTES     (1U << 0)   /* RGB565 words arrive big-endian    */
#define VIS_OPT_SWAP_RB        (1U << 1)   /* red and blue exchanged            */
#define VIS_OPT_MIRROR         (1U << 2)   /* sensor horizontal mirror (MVFP)   */
#define VIS_OPT_FLIP           (1U << 3)   /* sensor vertical flip (MVFP)       */

#define SHM_VIS_MAX_DET        (16U)
#define SHM_VIS_TOPK           (5U)

typedef struct {
    uint16_t x0, y0, x1, y1;           /* camera pixels                        */
    uint16_t cls;
    uint8_t  score;                    /* percent                              */
    uint8_t  _pad;
    char     label[20];
} shm_vis_det_t;

typedef struct {
    uint16_t cls;
    uint8_t  prob;                     /* percent                              */
    uint8_t  _pad;
    char     label[28];
} shm_vis_top_t;

typedef struct {
    volatile uint32_t seq;
    uint8_t  state;                    /* VIS_STATE_*                          */
    uint8_t  mode;                     /* VIS_MODE_* (requested)               */
    uint8_t  conf_pct;                 /* detection threshold                  */
    uint8_t  opts;                     /* VIS_OPT_*                            */
    uint8_t  has_cls;                  /* models linked into the firmware      */
    uint8_t  has_det;
    uint8_t  n_det;
    uint8_t  n_top;
    uint16_t in_w, in_h;               /* network input of the active model    */
    uint32_t frames;                   /* camera frames seen                   */
    uint32_t inferences;
    uint32_t result_id;                /* increments with every new result     */
    float    cam_fps;
    float    fps;                      /* inferences per second                */
    float    infer_ms;                 /* NPU time                             */
    float    pre_ms;                   /* resize + quantise                    */
    float    post_ms;                  /* decode + NMS / top-k                 */
    float    est_ms;                   /* Vela estimate for the model          */
    uint32_t arena_used;               /* bytes, as reported by TFLM           */
    char     model[24];                /* active model name                    */
    char     cls_model[24];
    char     det_model[24];
    char     detail[48];               /* human readable status / error       */
    shm_vis_det_t det[SHM_VIS_MAX_DET];
    shm_vis_top_t top[SHM_VIS_TOPK];
} shm_vision_t;

/* Small RGB565 preview for the web dashboard, outside the main block (it does
 * not fit the 32 KB window): two buffers in the unused part of
 * m33_m55_shared, also non-cacheable on CM55. shm.vision_frame says which
 * buffer is complete. */
#define VIS_PREVIEW_W          (160U)
#define VIS_PREVIEW_H          (120U)
#define VIS_PREVIEW_BYTES      (VIS_PREVIEW_W * VIS_PREVIEW_H * 2U)
#ifndef VIS_PREVIEW_ADDR
#define VIS_PREVIEW_ADDR       (0x262FC000UL + 0x00020000UL)
#endif

typedef struct {
    volatile uint32_t seq;
    uint32_t frame_no;                 /* 0 = nothing yet                      */
    uint8_t  buf;                      /* 0/1: buffer holding frame_no         */
    uint8_t  _pad[3];
} shm_vis_frame_t;

static inline uint8_t *vis_preview_buf(uint32_t i)
{
    return (uint8_t *)(VIS_PREVIEW_ADDR + ((i & 1U) * VIS_PREVIEW_BYTES));
}

/*------------------------------------ AI ------------------------------------*/
/* IMU samples for the motion AI: CM33 (sensor hub, 50 Hz) appends, CM55 reads.
 * Writer fills s[count % LEN] then bumps count; a reader that copies the
 * entries it needs and finds count moved by less than LEN - needed is safe. */
#define AI_IMU_RING_LEN        (64U)
typedef struct {
    volatile uint32_t count;           /* samples written so far              */
    float s[AI_IMU_RING_LEN][6];       /* ax ay az [m/s2], gx gy gz [dps]     */
} shm_imu_ring_t;

/* Exchange buffer for AI windows and model files (128 KB, not in the 32 KB
 * block): the free start of m33_m55_shared, non-cacheable on CM55. Only one
 * operation at a time: CM33 serialises them, CM55 answers in shm.ai. */
#ifndef AI_XBUF_ADDR           /* overridable for host-side unit tests */
#define AI_XBUF_ADDR           (0x262FC000UL)
#endif
#define AI_XBUF_SIZE           (0x00020000UL)
static inline uint8_t *ai_xbuf(void)
{
    return (uint8_t *)AI_XBUF_ADDR;
}

#define AI_SOURCES             (3U)      /* 0 motion, 1 sound, 2 radar      */
#define AI_SHM_LABELS          (8U)
typedef struct {
    uint8_t  loaded;                   /* a model is running                 */
    uint8_t  data_ok;                  /* the sensor delivers                */
    uint8_t  n_labels;
    int8_t   top;                      /* label index, -1 = below threshold  */
    uint8_t  score;                    /* top probability, percent           */
    uint8_t  threshold;                /* percent                            */
    uint8_t  prob[AI_SHM_LABELS];      /* percent                            */
    uint16_t infer_us;                 /* features + network, last run       */
    uint32_t runs;
    char     name[29];
    char     labels[AI_SHM_LABELS][24];  /* UTF-8, NUL terminated            */
} shm_ai_src_t;

typedef struct {
    volatile uint32_t seq;
    uint8_t      alive;                /* CM55 AI task running               */
    uint8_t      _pad[3];
    shm_ai_src_t src[AI_SOURCES];
    /* answer to the last CMD_AI_* that used the exchange buffer */
    uint32_t     xb_done;              /* bumped after each operation        */
    int32_t      xb_status;            /* 0 ok, <0 failed                    */
    uint32_t     xb_len;               /* bytes left in the buffer (capture) */
    char         xb_msg[48];
} shm_ai_t;

/*---------------------------------- commands --------------------------------*/
typedef enum {
    CMD_NONE = 0,
    /* -> CM33 */
    CMD_LED_SET,          /* arg0 = led 0/1, arg1 = 0 off / 1 on            */
    CMD_LED_TOGGLE,       /* arg0 = led 0/1                                 */
    CMD_MAG_CAL_RESET,    /* restart compass hard-iron calibration          */
    CMD_WIFI_SCAN,        /* start a scan, results in shm.wifi_scan          */
    CMD_WIFI_JOIN,        /* credentials in shm.wifi_join                   */
    CMD_WIFI_AP_TOGGLE,   /* arg1 = 1 start / 0 stop SoftAP                 */
    CMD_CAM_POWER,        /* arg1 = 1 camera on (P17.7 low) / 0 off         */
    CMD_MQTT_ENABLE,      /* arg1 = 1 connect / 0 disconnect MQTT           */
    /* -> CM55 */
    CMD_RGB_CLEAR = 32,   /*                                                */
    CMD_RGB_FILL,         /* arg1 = color 0..7                              */
    CMD_RGB_PIXEL,        /* arg0 = x | (y << 8), arg1 = color              */
    CMD_RGB_MODE,         /* arg1 = RGB_MODE_*                               */
    CMD_UI_PAGE,          /* arg1 = page index                              */
    CMD_UI_TOAST,         /* text in cmd.text                               */
    CMD_VIS_ENABLE,       /* arg1 = 1 start / 0 stop camera + inference     */
    CMD_VIS_MODE,         /* arg1 = VIS_MODE_*                               */
    CMD_VIS_CONF,         /* arg1 = detection threshold, percent 5..95      */
    CMD_VIS_OPTS,         /* arg1 = VIS_OPT_* bits                          */
    CMD_AI_CAPTURE,       /* arg0 = source: next full window -> AI xbuf     */
    CMD_AI_LOAD,          /* arg0 = source, arg1 = model bytes in AI xbuf   */
    CMD_AI_UNLOAD,        /* arg0 = source                                  */
    CMD_AI_THRESH,        /* arg0 = source, arg1 = threshold percent        */
} app_cmd_id_t;

#define RGB_MODE_MANUAL        (0U)   /* only explicit pixel/fill commands   */
#define RGB_MODE_LEVEL         (1U)   /* bar graph of the four pots          */
#define RGB_MODE_COMPASS       (2U)   /* arrow following the heading         */
#define RGB_MODE_RADAR         (3U)   /* presence / motion meter             */
#define RGB_MODE_SOUND         (4U)   /* microphone VU meter                 */
#define RGB_MODE_COUNT         (5U)

typedef struct {
    uint16_t id;                 /* app_cmd_id_t */
    uint16_t arg0;
    int32_t  arg1;
    char     text[96];           /* UTF-8; ~31 Thai letters */
} app_cmd_t;

#define APP_CMDQ_LEN           (32U)            /* power of two */
typedef struct {
    volatile uint32_t head;      /* written by producer */
    volatile uint32_t tail;      /* written by consumer */
    app_cmd_t q[APP_CMDQ_LEN];
} app_cmdq_t;

/*--------------------------------- the block --------------------------------*/
typedef struct {
    volatile uint32_t magic;
    volatile uint32_t version;
    volatile uint32_t cm33_heartbeat;
    volatile uint32_t cm55_heartbeat;
    volatile uint32_t cm55_ready;      /* CM55 sets 1 once its tasks run    */

    shm_cm33_sensors_t s33;
    shm_cm55_sensors_t s55;
    shm_net_t          net;
    shm_wifi_scan_t    wifi_scan;
    shm_wifi_join_t    wifi_join;
    shm_vision_t       vision;
    shm_vis_frame_t    vision_frame;
    shm_mqtt_t         mqtt;
    shm_imu_ring_t     imu;
    shm_ai_t           ai;

    app_cmdq_t         to_cm33;
    app_cmdq_t         to_cm55;
} app_shared_t;

/* Compile-time guard: the block must fit the reserved window. */
typedef char app_shared_size_check[(sizeof(app_shared_t) <= APP_SHARED_MAX_SIZE) ? 1 : -1];

static inline app_shared_t *app_shm(void)
{
    return (app_shared_t *)APP_SHARED_ADDR;
}

static inline bool app_shm_valid(void)
{
    return (app_shm()->magic == APP_SHARED_MAGIC) &&
           (app_shm()->version == APP_SHARED_VERSION);
}

/*------------------------------ sequence lock -------------------------------*/
static inline void shm_write_begin(volatile uint32_t *seq)
{
    *seq = *seq + 1U;            /* odd: write in progress */
    __DMB();
}

static inline void shm_write_end(volatile uint32_t *seq)
{
    __DMB();
    *seq = *seq + 1U;            /* even: stable */
}

/* Publish a whole seqlocked block. `dst` and `src` both start with the
 * `seq` word; everything after it is copied, `seq` itself is never
 * overwritten (a reader must never see it change except through the lock). */
static inline void shm_publish(volatile void *dst, const void *src, size_t len)
{
    volatile uint32_t *seq = (volatile uint32_t *)dst;
    shm_write_begin(seq);
    memcpy((uint8_t *)dst + sizeof(uint32_t), (const uint8_t *)src + sizeof(uint32_t),
           len - sizeof(uint32_t));
    shm_write_end(seq);
}

/* Copy a seqlocked block into `dst`. Returns false if the writer kept it busy
 * for every retry (caller keeps its previous copy). */
static inline bool shm_read(const volatile void *src, void *dst, size_t len)
{
    const volatile uint32_t *seq = (const volatile uint32_t *)src;
    for (uint32_t tries = 0U; tries < 8U; tries++) {
        uint32_t s1 = *seq;
        if ((s1 & 1U) != 0U) {
            continue;
        }
        __DMB();
        memcpy(dst, (const void *)src, len);
        __DMB();
        if (*seq == s1) {
            return true;
        }
    }
    return false;
}

/*------------------------------- command rings ------------------------------*/
static inline bool app_cmdq_push(app_cmdq_t *q, const app_cmd_t *cmd)
{
    uint32_t head = q->head;
    if ((head - q->tail) >= APP_CMDQ_LEN) {
        return false;                                   /* full */
    }
    q->q[head & (APP_CMDQ_LEN - 1U)] = *cmd;
    __DMB();
    q->head = head + 1U;
    return true;
}

static inline bool app_cmdq_pop(app_cmdq_t *q, app_cmd_t *out)
{
    uint32_t tail = q->tail;
    if (tail == q->head) {
        return false;                                   /* empty */
    }
    __DMB();
    *out = q->q[tail & (APP_CMDQ_LEN - 1U)];
    __DMB();
    q->tail = tail + 1U;
    return true;
}

#ifdef __cplusplus
}
#endif

#endif /* APP_SHARED_H */
