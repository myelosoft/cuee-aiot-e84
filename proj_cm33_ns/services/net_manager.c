/*******************************************************************************
 * net_manager.c — Wi-Fi (CYW55513 over SDIO) for CM33_NS
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * SDIO bring-up follows the Infineon PSoC Edge Wi-Fi code examples (also used
 * by the TESAIoT SDK wifi_init.c).
 ******************************************************************************/
#include "net_manager.h"

#include <stdio.h>
#include <string.h>

#include "cybsp.h"
#include "cy_sysint.h"
#include "cy_sd_host.h"
#include "mtb_hal_sdio.h"
#include "cy_wcm.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "api.h"
#include "app_config.h"
#include "app_shared.h"
#include "settings.h"

#define NET_TASK_STACK          (4096U)
#define NET_TASK_PRIO           (tskIDLE_PRIORITY + 2U)
#define NET_QUEUE_LEN           (8U)
#define NET_STATUS_PERIOD_MS    (1000U)

#define SDIO_IRQ_PRIORITY       (7U)
#define HOST_WAKE_IRQ_PRIORITY  (2U)
#define SDIO_FREQ_HZ            (25000000UL)
#define SDIO_BLOCK_SIZE         (64U)

typedef enum {
    NREQ_JOIN = 1,
    NREQ_SCAN,
    NREQ_AP_ON,
    NREQ_AP_OFF,
    NREQ_EVT_LINK_DOWN,
    NREQ_EVT_LINK_UP,
} nreq_type_t;

typedef struct {
    nreq_type_t type;
    char        ssid[33];
    char        pass[65];
} nreq_t;

static QueueHandle_t          s_q;
static mtb_hal_sdio_t         s_sdio;
static cy_stc_sd_host_context_t s_sdhc_ctx;
static cy_wcm_config_t        s_wcm_cfg;

/* net-task-owned state */
static char       s_sta_ssid[33];
static char       s_sta_pass[65];
static bool       s_sta_up;
static bool       s_ap_up;
static bool       s_ap_user;          /* SoftAP switched on by hand */
static bool       s_save_creds;       /* save s_sta_* once this join works */
static uint8_t    s_state = NET_STATE_INIT;
static char       s_err[48];
static char       s_ap_ssid[33];
static char       s_mac[18];
static uint32_t   s_attempts;

/* touched from other contexts */
static volatile uint32_t s_http_requests;
static volatile int32_t  s_ap_clients;
static volatile bool     s_stack_up;

/* scan collection (WCM thread) */
static shm_wifi_ap_t     s_scan_tmp[SHM_WIFI_SCAN_MAX];
static volatile uint8_t  s_scan_cnt;
static volatile bool     s_scan_busy;
static volatile bool     s_scan_done;

/*----------------------------------------------------------------------------*/
static void sdio_isr(void)
{
    mtb_hal_sdio_process_interrupt(&s_sdio);
}

static void host_wake_isr(void)
{
    mtb_hal_gpio_process_interrupt(&s_wcm_cfg.wifi_host_wake_pin);
}

static cy_rslt_t wifi_hw_init(void)
{
    const cy_stc_sysint_t sdio_irq = {
        .intrSrc = CYBSP_WIFI_SDIO_IRQ, .intrPriority = SDIO_IRQ_PRIORITY
    };
    const cy_stc_sysint_t wake_irq = {
        .intrSrc = CYBSP_WIFI_HOST_WAKE_IRQ, .intrPriority = HOST_WAKE_IRQ_PRIORITY
    };
    mtb_hal_sdio_cfg_t sdio_cfg;
    cy_rslt_t r;

    if (CY_SYSINT_SUCCESS != Cy_SysInt_Init(&sdio_irq, sdio_isr)) {
        return CY_RSLT_TYPE_ERROR;
    }
    NVIC_EnableIRQ(CYBSP_WIFI_SDIO_IRQ);

    r = mtb_hal_sdio_setup(&s_sdio, &CYBSP_WIFI_SDIO_sdio_hal_config, NULL, &s_sdhc_ctx);
    if (CY_RSLT_SUCCESS != r) {
        return r;
    }
    Cy_SD_Host_Enable(CYBSP_WIFI_SDIO_HW);
    (void)Cy_SD_Host_Init(CYBSP_WIFI_SDIO_HW, CYBSP_WIFI_SDIO_sdio_hal_config.host_config,
                          &s_sdhc_ctx);
    (void)Cy_SD_Host_SetHostBusWidth(CYBSP_WIFI_SDIO_HW, CY_SD_HOST_BUS_WIDTH_4_BIT);

    sdio_cfg.frequencyhal_hz = SDIO_FREQ_HZ;
    sdio_cfg.block_size      = SDIO_BLOCK_SIZE;
    (void)mtb_hal_sdio_configure(&s_sdio, &sdio_cfg);

    memset(&s_wcm_cfg, 0, sizeof(s_wcm_cfg));
    (void)mtb_hal_gpio_setup(&s_wcm_cfg.wifi_wl_pin, CYBSP_WIFI_WL_REG_ON_PORT_NUM,
                             CYBSP_WIFI_WL_REG_ON_PIN);
    (void)mtb_hal_gpio_setup(&s_wcm_cfg.wifi_host_wake_pin, CYBSP_WIFI_HOST_WAKE_PORT_NUM,
                             CYBSP_WIFI_HOST_WAKE_PIN);
    if (CY_SYSINT_SUCCESS != Cy_SysInt_Init(&wake_irq, host_wake_isr)) {
        return CY_RSLT_TYPE_ERROR;
    }
    NVIC_EnableIRQ(CYBSP_WIFI_HOST_WAKE_IRQ);

    s_wcm_cfg.interface               = CY_WCM_INTERFACE_TYPE_AP_STA;
    s_wcm_cfg.wifi_interface_instance = &s_sdio;
    return cy_wcm_init(&s_wcm_cfg);
}

/*----------------------------------------------------------------------------*/
static void ip_to_str(const cy_wcm_ip_address_t *ip, char *out, size_t cap)
{
    uint32_t v = ip->ip.v4;              /* network byte order */
    (void)snprintf(out, cap, "%lu.%lu.%lu.%lu",
                   (unsigned long)(v & 0xFFU), (unsigned long)((v >> 8) & 0xFFU),
                   (unsigned long)((v >> 16) & 0xFFU), (unsigned long)((v >> 24) & 0xFFU));
}

static void set_error(const char *msg, cy_rslt_t r)
{
    (void)snprintf(s_err, sizeof(s_err), "%s (0x%08lX)", msg, (unsigned long)r);
    printf("[NET] %s\r\n", s_err);
}

static void publish_status(void)
{
    app_shared_t *shm = app_shm();
    shm_net_t n;
    memset(&n, 0, sizeof(n));

    n.state      = s_state;
    n.ap_active  = s_ap_up ? 1U : 0U;
    n.ap_clients = (uint8_t)((s_ap_clients < 0) ? 0 : s_ap_clients);
    (void)strncpy(n.sta_ssid, s_sta_ssid, sizeof(n.sta_ssid) - 1U);
    (void)strncpy(n.ap_ssid, s_ap_ssid, sizeof(n.ap_ssid) - 1U);
    (void)strncpy(n.mac, s_mac, sizeof(n.mac) - 1U);
    (void)strncpy(n.last_error, s_err, sizeof(n.last_error) - 1U);
    n.http_requests    = s_http_requests;
    n.connect_attempts = s_attempts;

    if (s_sta_up) {
        cy_wcm_ip_address_t ip;
        cy_wcm_associated_ap_info_t info;
        if (CY_RSLT_SUCCESS == cy_wcm_get_ip_addr(CY_WCM_INTERFACE_TYPE_STA, &ip)) {
            ip_to_str(&ip, n.sta_ip, sizeof(n.sta_ip));
        }
        if (CY_RSLT_SUCCESS == cy_wcm_get_associated_ap_info(&info)) {
            n.rssi    = (int8_t)info.signal_strength;
            n.channel = info.channel;
        }
    }
    if (s_ap_up) {
        (void)strncpy(n.ap_ip, WIFI_AP_IP, sizeof(n.ap_ip) - 1U);
        (void)strncpy(n.ap_pass, WIFI_AP_PASSWORD, sizeof(n.ap_pass) - 1U);
    }

    shm_publish(&shm->net, &n, sizeof(n));
}

/*----------------------------------------------------------------------------*/
static void wcm_event_cb(cy_wcm_event_t event, cy_wcm_event_data_t *data)
{
    (void)data;
    nreq_t r;
    memset(&r, 0, sizeof(r));
    switch (event) {
    case CY_WCM_EVENT_DISCONNECTED:
        r.type = NREQ_EVT_LINK_DOWN;
        (void)xQueueSend(s_q, &r, 0);
        break;
    case CY_WCM_EVENT_RECONNECTED:
    case CY_WCM_EVENT_IP_CHANGED:
        r.type = NREQ_EVT_LINK_UP;
        (void)xQueueSend(s_q, &r, 0);
        break;
    case CY_WCM_EVENT_STA_JOINED_SOFTAP:
        s_ap_clients++;
        break;
    case CY_WCM_EVENT_STA_LEFT_SOFTAP:
        s_ap_clients--;
        break;
    default:
        break;
    }
}

static void scan_cb(cy_wcm_scan_result_t *res, void *user, cy_wcm_scan_status_t status)
{
    (void)user;
    if (CY_WCM_SCAN_COMPLETE == status) {
        s_scan_done = true;
        return;
    }
    if ((NULL == res) || (0U == res->SSID[0])) {
        return;                                    /* hidden network */
    }
    uint8_t n = s_scan_cnt;
    /* de-duplicate by SSID, keep the strongest */
    for (uint8_t i = 0U; i < n; i++) {
        if (0 == strncmp(s_scan_tmp[i].ssid, (const char *)res->SSID, 32)) {
            if (res->signal_strength > s_scan_tmp[i].rssi) {
                s_scan_tmp[i].rssi    = (int8_t)res->signal_strength;
                s_scan_tmp[i].channel = res->channel;
            }
            return;
        }
    }
    if (n >= SHM_WIFI_SCAN_MAX) {
        return;
    }
    memset(&s_scan_tmp[n], 0, sizeof(s_scan_tmp[n]));
    (void)strncpy(s_scan_tmp[n].ssid, (const char *)res->SSID, 32);
    s_scan_tmp[n].rssi    = (int8_t)res->signal_strength;
    s_scan_tmp[n].channel = res->channel;
    s_scan_tmp[n].secure  = (CY_WCM_SECURITY_OPEN != res->security) ? 1U : 0U;
    s_scan_cnt = (uint8_t)(n + 1U);
}

static void publish_scan(bool busy)
{
    app_shared_t *shm = app_shm();
    shm_write_begin(&shm->wifi_scan.seq);
    shm->wifi_scan.busy = busy ? 1U : 0U;
    if (!busy) {
        /* strongest first */
        uint8_t n = s_scan_cnt;
        for (uint8_t i = 1U; i < n; i++) {
            shm_wifi_ap_t k = s_scan_tmp[i];
            int j = (int)i - 1;
            while ((j >= 0) && (s_scan_tmp[j].rssi < k.rssi)) {
                s_scan_tmp[j + 1] = s_scan_tmp[j];
                j--;
            }
            s_scan_tmp[j + 1] = k;
        }
        memcpy(shm->wifi_scan.ap, s_scan_tmp, sizeof(s_scan_tmp));
        shm->wifi_scan.count = n;
        shm->wifi_scan.scan_id++;
    }
    shm_write_end(&shm->wifi_scan.seq);
}

/*----------------------------------------------------------------------------*/
static void ap_start(void)
{
    if (s_ap_up) {
        return;
    }
    cy_wcm_ap_config_t ap;
    memset(&ap, 0, sizeof(ap));
    (void)strncpy((char *)ap.ap_credentials.SSID, s_ap_ssid, CY_WCM_MAX_SSID_LEN);
    (void)strncpy((char *)ap.ap_credentials.password, WIFI_AP_PASSWORD, CY_WCM_MAX_PASSPHRASE_LEN);
    ap.ap_credentials.security = CY_WCM_SECURITY_WPA2_AES_PSK;
    ap.band    = CY_WCM_WIFI_BAND_2_4GHZ;
    ap.channel = WIFI_AP_CHANNEL;
    /* One radio: with the station up, the SoftAP must share its channel. */
    cy_wcm_associated_ap_info_t info;
    if (s_sta_up && (CY_RSLT_SUCCESS == cy_wcm_get_associated_ap_info(&info)) && (0U != info.channel)) {
        ap.channel = info.channel;
        ap.band    = (info.channel > 14U) ? CY_WCM_WIFI_BAND_5GHZ : CY_WCM_WIFI_BAND_2_4GHZ;
    }
    (void)cy_wcm_set_ap_ip_setting(&ap.ip_settings, WIFI_AP_IP, WIFI_AP_NETMASK, WIFI_AP_IP,
                                   CY_WCM_IP_VER_V4);
    cy_rslt_t r = cy_wcm_start_ap(&ap);
    if (CY_RSLT_SUCCESS == r) {
        s_ap_up = true;
        s_ap_clients = 0;
        printf("[NET] SoftAP \"%s\" (ch %u) up, password \"%s\", http://%s/\r\n",
               s_ap_ssid, (unsigned)ap.channel, WIFI_AP_PASSWORD, WIFI_AP_IP);
    } else {
        set_error("SoftAP start failed", r);
    }
}

static void ap_stop(void)
{
    if (!s_ap_up) {
        return;
    }
    (void)cy_wcm_stop_ap();
    s_ap_up = false;
    printf("[NET] SoftAP stopped\r\n");
}

static void sta_connect(void)
{
    if ('\0' == s_sta_ssid[0]) {
        s_state = NET_STATE_AP_ONLY;
        ap_start();
        return;
    }
    if (s_sta_up) {
        (void)cy_wcm_disconnect_ap();
        s_sta_up = false;
    }

    cy_wcm_connect_params_t p;
    cy_wcm_ip_address_t ip;
    memset(&p, 0, sizeof(p));
    (void)strncpy((char *)p.ap_credentials.SSID, s_sta_ssid, CY_WCM_MAX_SSID_LEN);
    (void)strncpy((char *)p.ap_credentials.password, s_sta_pass, CY_WCM_MAX_PASSPHRASE_LEN);
    p.ap_credentials.security = ('\0' == s_sta_pass[0]) ? CY_WCM_SECURITY_OPEN : WIFI_STA_SECURITY;

    /* The radio cannot hold the SoftAP on its channel while it searches for
     * the router on another one, so the setup AP goes down for the join and
     * comes back only if the join fails. A phone on the SoftAP loses it for
     * those seconds; the LCD shows the new address when the join works. */
    ap_stop();

    s_state = NET_STATE_CONNECTING;
    s_err[0] = '\0';
    publish_status();

    cy_rslt_t r = CY_RSLT_TYPE_ERROR;
    for (uint32_t i = 0U; i < WIFI_STA_RETRIES; i++) {
        s_attempts++;
        printf("[NET] joining \"%s\" (try %lu/%lu)\r\n", s_sta_ssid,
               (unsigned long)(i + 1U), (unsigned long)WIFI_STA_RETRIES);
        r = cy_wcm_connect_ap(&p, &ip);
        if (CY_RSLT_SUCCESS == r) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1500));
    }

    if (CY_RSLT_SUCCESS == r) {
        char buf[16];
        ip_to_str(&ip, buf, sizeof(buf));
        s_sta_up = true;
        s_state  = NET_STATE_CONNECTED;
        printf("[NET] connected to \"%s\", dashboard: http://%s/\r\n", s_sta_ssid, buf);
        if (s_save_creds) {
            /* remembered across power cycles (/cuee/wifi.cfg) */
            char f[200];
            size_t n = api_form_add(f, sizeof(f), 0U, "ssid", s_sta_ssid);
            n = api_form_add(f, sizeof(f), n, "pass", s_sta_pass);
            (void)settings_put("wifi", f, n);
        }
        if (s_ap_user) {
            ap_start();                  /* back on, now on the router's channel */
        }
    } else {
        set_error("join failed", r);
        s_save_creds = false;
        s_state = NET_STATE_AP_ONLY;
        ap_start();
    }
}

static void do_scan(void)
{
    if (s_scan_busy) {
        return;
    }
    s_scan_cnt  = 0U;
    s_scan_done = false;
    s_scan_busy = true;
    publish_scan(true);
    cy_rslt_t r = cy_wcm_start_scan(scan_cb, NULL, NULL);
    if (CY_RSLT_SUCCESS != r) {
        set_error("scan failed", r);
        s_scan_busy = false;
        publish_scan(false);
        return;
    }
    for (uint32_t t = 0U; (t < 150U) && !s_scan_done; t++) {      /* <= 15 s */
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!s_scan_done) {
        (void)cy_wcm_stop_scan();
    }
    s_scan_busy = false;
    publish_scan(false);
    printf("[NET] scan: %u networks\r\n", (unsigned)s_scan_cnt);
}

/*----------------------------------------------------------------------------*/
static void net_task(void *arg)
{
    (void)arg;
    s_state = NET_STATE_INIT;
    publish_status();

    cy_rslt_t r = wifi_hw_init();
    if (CY_RSLT_SUCCESS != r) {
        set_error("Wi-Fi init failed", r);
        s_state = NET_STATE_ERROR;
        for (;;) {
            publish_status();
            vTaskDelay(pdMS_TO_TICKS(NET_STATUS_PERIOD_MS));
        }
    }
    (void)cy_wcm_register_event_callback(wcm_event_cb);
    s_stack_up = true;

    cy_wcm_mac_t mac;
    if (CY_RSLT_SUCCESS == cy_wcm_get_mac_addr(CY_WCM_INTERFACE_TYPE_STA, &mac)) {
        (void)snprintf(s_mac, sizeof(s_mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                       mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        (void)snprintf(s_ap_ssid, sizeof(s_ap_ssid), "%s%02X%02X", WIFI_AP_SSID_PREFIX,
                       mac[4], mac[5]);
    } else {
        (void)snprintf(s_ap_ssid, sizeof(s_ap_ssid), "%sSETUP", WIFI_AP_SSID_PREFIX);
    }
    printf("[NET] Wi-Fi ready, MAC %s\r\n", s_mac);

    (void)strncpy(s_sta_ssid, WIFI_STA_SSID, sizeof(s_sta_ssid) - 1U);
    (void)strncpy(s_sta_pass, WIFI_STA_PASSWORD, sizeof(s_sta_pass) - 1U);
    {
        /* a network joined from the web page / LCD wins over app_config.h */
        char f[200];
        char ss[33];
        if ((settings_get("wifi", f, sizeof(f)) > 0) && api_form_get(f, "ssid", ss, sizeof(ss)) &&
            ('\0' != ss[0])) {
            memset(s_sta_ssid, 0, sizeof(s_sta_ssid));
            memset(s_sta_pass, 0, sizeof(s_sta_pass));
            memcpy(s_sta_ssid, ss, strlen(ss));
            (void)api_form_get(f, "pass", s_sta_pass, sizeof(s_sta_pass));
            printf("[NET] using saved network \"%s\"\r\n", s_sta_ssid);
        }
    }
    sta_connect();
    publish_status();

    TickType_t last_pub = xTaskGetTickCount();
    for (;;) {
        nreq_t req;
        if (pdTRUE == xQueueReceive(s_q, &req, pdMS_TO_TICKS(200))) {
            switch (req.type) {
            case NREQ_JOIN:
                (void)memcpy(s_sta_ssid, req.ssid, sizeof(s_sta_ssid));
                (void)memcpy(s_sta_pass, req.pass, sizeof(s_sta_pass));
                s_save_creds = true;
                sta_connect();
                break;
            case NREQ_SCAN:
                do_scan();
                break;
            case NREQ_AP_ON:
                s_ap_user = true;
                ap_start();
                break;
            case NREQ_AP_OFF:
                s_ap_user = false;
                ap_stop();
                break;
            case NREQ_EVT_LINK_DOWN:
                /* Events are queued: a disconnect we caused ourselves (re-join)
                 * may arrive after the new link is already up, so ask WCM. */
                if (0U == cy_wcm_is_connected_to_ap()) {
                    if (s_sta_up) {
                        printf("[NET] station link lost\r\n");
                    }
                    s_sta_up = false;
                    s_state  = NET_STATE_AP_ONLY;
                    ap_start();
                }
                break;
            case NREQ_EVT_LINK_UP:
                if ((0U != cy_wcm_is_connected_to_ap()) && !s_sta_up) {
                    printf("[NET] station link restored\r\n");
                    s_sta_up = true;
                    s_state  = NET_STATE_CONNECTED;
                    if (!s_ap_user) {
                        ap_stop();               /* it was only up for setup */
                    }
                }
                break;
            default:
                break;
            }
            publish_status();
        }

        TickType_t now = xTaskGetTickCount();
        if ((now - last_pub) >= pdMS_TO_TICKS(NET_STATUS_PERIOD_MS)) {
            last_pub = now;
            publish_status();
        }
    }
}

/*----------------------------------------------------------------------------*/
bool net_manager_start(void)
{
    s_q = xQueueCreate(NET_QUEUE_LEN, sizeof(nreq_t));
    if (NULL == s_q) {
        return false;
    }
    return (pdPASS == xTaskCreate(net_task, "net", NET_TASK_STACK, NULL, NET_TASK_PRIO, NULL));
}

bool net_request_join(const char *ssid, const char *password)
{
    if ((NULL == ssid) || ('\0' == ssid[0]) || (strlen(ssid) > 32U) ||
        ((NULL != password) && (strlen(password) > 64U)) || (NULL == s_q)) {
        return false;
    }
    nreq_t r;
    memset(&r, 0, sizeof(r));
    r.type = NREQ_JOIN;
    (void)strncpy(r.ssid, ssid, sizeof(r.ssid) - 1U);
    if (NULL != password) {
        (void)strncpy(r.pass, password, sizeof(r.pass) - 1U);
    }
    return (pdTRUE == xQueueSend(s_q, &r, 0));
}

bool net_request_scan(void)
{
    nreq_t r;
    memset(&r, 0, sizeof(r));
    r.type = NREQ_SCAN;
    return (NULL != s_q) && (pdTRUE == xQueueSend(s_q, &r, 0));
}

bool net_request_ap(bool on)
{
    nreq_t r;
    memset(&r, 0, sizeof(r));
    r.type = on ? NREQ_AP_ON : NREQ_AP_OFF;
    return (NULL != s_q) && (pdTRUE == xQueueSend(s_q, &r, 0));
}

bool net_stack_ready(void)
{
    return s_stack_up;
}

void net_note_http_request(void)
{
    s_http_requests++;
}
