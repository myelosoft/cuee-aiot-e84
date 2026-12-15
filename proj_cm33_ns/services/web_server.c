/*******************************************************************************
 * web_server.c — HTTP dashboard + REST API (CM33_NS, lwIP BSD sockets)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 *   GET  /                      dashboard (web/dashboard.html, embedded)
 *   GET  /api/vision/frame      latest 160x120 RGB565 (little-endian) preview, raw bytes
 *   POST /api/ai/capture?src=   record the next window of a sensor, raw bytes back
 *   POST /api/ai/model?src=     body = CAI1 model file (up to 128 KB, streamed)
 *   /api/...                    JSON API, see api.c (shared with MQTT)
 *
 * Parameters may come in the query string or an x-www-form-urlencoded body.
 ******************************************************************************/
#include "web_server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "lwip/sockets.h"

#include "app_config.h"
#include "ai_link.h"
#include "api.h"
#include "app_shared.h"
#include "net_manager.h"
#include "web_page.h"

#define WEB_TASK_STACK      (2048U)     /* words; buffers are static */
#define WEB_TASK_PRIO       (tskIDLE_PRIORITY + 2U)
#define REQ_MAX             (2048U)
#define BODY_MAX            (4200U)     /* a PEM CA certificate fits */
#define RESP_MAX            (6144U)     /* /api/modbus with 16 points + traffic log */
#define SOCK_TIMEOUT_MS     (3000)

typedef struct {
    char method[8];
    char path[64];
    char query[256];
    char body[BODY_MAX + 1U];
    /* raw uploads (/api/ai/model): the body is NOT read into body[] */
    bool        raw;
    size_t      clen;
    const char *lead;          /* body bytes that came with the headers */
    size_t      lead_len;
} http_req_t;

static char s_req_buf[REQ_MAX + 1U];
static char s_resp[RESP_MAX];
static http_req_t s_req;

/*============================================================================*
 * sending
 *============================================================================*/
static bool send_all(int fd, const char *data, size_t len)
{
    while (len > 0U) {
        int n = lwip_send(fd, data, (len > 1460U) ? 1460U : len, 0);
        if (n <= 0) {
            return false;
        }
        data += n;
        len  -= (size_t)n;
    }
    return true;
}

static void send_response_enc(int fd, int code, const char *ctype, const char *enc, const char *body, size_t len)
{
    char hdr[320];
    const char *txt = (200 == code) ? "OK" : (400 == code) ? "Bad Request" :
                      (403 == code) ? "Forbidden" : (404 == code) ? "Not Found" :
                      (405 == code) ? "Method Not Allowed" :
                      (503 == code) ? "Service Unavailable" : "Error";
    int h = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: %s\r\n"
                     "%s"
                     "Content-Length: %u\r\n"
                     "Cache-Control: no-store\r\n"
                     "Access-Control-Allow-Origin: *\r\n"
                     "Connection: close\r\n\r\n",
                     code, txt, ctype, (NULL != enc) ? enc : "", (unsigned)len);
    if ((h > 0) && send_all(fd, hdr, (size_t)h) && (len > 0U)) {
        (void)send_all(fd, body, len);
    }
}

static void send_response(int fd, int code, const char *ctype, const char *body, size_t len)
{
    send_response_enc(fd, code, ctype, NULL, body, len);
}

static void send_err(int fd, int code, const char *msg)
{
    char b[128];
    int n = snprintf(b, sizeof(b), "{\"ok\":false,\"error\":\"%s\"}", msg);
    send_response(fd, code, "application/json", b, (n > 0) ? (size_t)n : 0U);
}

static void api_vision_frame(int fd)
{
    shm_vis_frame_t f;
    if (!shm_read(&app_shm()->vision_frame, &f, sizeof(f)) || (0U == f.frame_no)) {
        send_err(fd, 404, "no frame yet");
        return;
    }
    /* The CM55 writes the other buffer next, at most every 200 ms. */
    send_response(fd, 200, "application/octet-stream", (const char *)vis_preview_buf(f.buf),
                  VIS_PREVIEW_BYTES);
}

/*============================================================================*
 * AI: windows out, models in (both through the 128 KB exchange buffer)
 *============================================================================*/
static int query_src(const char *q)
{
    char v[12];
    return api_form_get(q, "src", v, sizeof(v)) ? ai_link_src(v) : -1;
}

static void api_ai_capture(int fd, const char *query)
{
    int src = query_src(query);
    char err[48];
    uint32_t len = 0U;
    if (src < 0) {
        send_err(fd, 400, "src=motion|sound|radar");
        return;
    }
    if (!ai_link_lock(3000U)) {
        send_err(fd, 503, "AI busy");
        return;
    }
    if (ai_link_capture((uint32_t)src, &len, err, sizeof(err))) {
        send_response(fd, 200, "application/octet-stream", (const char *)ai_xbuf(), len);
    } else {
        send_err(fd, 503, err);
    }
    ai_link_unlock();
}

static void api_ai_model(int fd, const http_req_t *r)
{
    int src = query_src(r->query);
    char err[48];
    if ((src < 0) || (r->clen < 16U) || (r->clen > AI_XBUF_SIZE)) {
        send_err(fd, 400, (src < 0) ? "src=motion|sound|radar" : "model must be 16 B .. 128 KB");
        return;                     /* the connection closes; the rest is dropped */
    }
    if (!ai_link_lock(3000U)) {
        send_err(fd, 503, "AI busy");
        return;
    }
    uint8_t *dst = ai_xbuf();
    memcpy(dst, r->lead, r->lead_len);
    size_t have = r->lead_len;
    while (have < r->clen) {
        int n = lwip_recv(fd, &dst[have], r->clen - have, 0);
        if (n <= 0) {
            break;
        }
        have += (size_t)n;
    }
    if (have != r->clen) {
        send_err(fd, 400, "upload cut short");
    } else if (ai_link_load((uint32_t)src, (uint32_t)have, true, err, sizeof(err))) {
        send_response(fd, 200, "application/json", "{\"ok\":true}", 11U);
    } else {
        send_err(fd, 400, err);
    }
    ai_link_unlock();
}

/*============================================================================*
 * request parsing / routing
 *============================================================================*/
static bool read_request(int fd, http_req_t *r)
{
    size_t got = 0U;
    char *hdr_end = NULL;
    memset(r, 0, sizeof(*r));

    while ((got < REQ_MAX) && (NULL == hdr_end)) {
        int n = lwip_recv(fd, &s_req_buf[got], REQ_MAX - got, 0);
        if (n <= 0) {
            return false;
        }
        got += (size_t)n;
        s_req_buf[got] = '\0';
        hdr_end = strstr(s_req_buf, "\r\n\r\n");
    }
    if (NULL == hdr_end) {
        return false;
    }

    /* request line */
    char *sp1 = strchr(s_req_buf, ' ');
    char *sp2 = (NULL != sp1) ? strchr(sp1 + 1, ' ') : NULL;
    if ((NULL == sp1) || (NULL == sp2) || ((size_t)(sp1 - s_req_buf) >= sizeof(r->method))) {
        return false;
    }
    memcpy(r->method, s_req_buf, (size_t)(sp1 - s_req_buf));
    char *target = sp1 + 1;
    *sp2 = '\0';
    char *q = strchr(target, '?');
    if (NULL != q) {
        *q++ = '\0';
        (void)strncpy(r->query, q, sizeof(r->query) - 1U);
    }
    (void)strncpy(r->path, target, sizeof(r->path) - 1U);

    /* body (Content-Length only) */
    size_t clen = 0U;
    char *cl = strstr(sp2 + 1, "Content-Length:");
    if (NULL == cl) {
        cl = strstr(sp2 + 1, "content-length:");
    }
    if ((NULL != cl) && (cl < hdr_end)) {
        clen = (size_t)strtoul(cl + 15, NULL, 10);
    }
    char *body = hdr_end + 4;
    size_t have = got - (size_t)(body - s_req_buf);
    if ((0 == strcmp(r->method, "POST")) && (0 == strcmp(r->path, "/api/ai/model"))) {
        r->raw = true;
        r->clen = clen;
        r->lead = body;
        r->lead_len = (have > clen) ? clen : have;
        return true;
    }
    if (clen > BODY_MAX) {
        clen = BODY_MAX;
    }
    if (have > clen) {
        have = clen;
    }
    memcpy(r->body, body, have);
    while (have < clen) {
        int n = lwip_recv(fd, &r->body[have], clen - have, 0);
        if (n <= 0) {
            break;
        }
        have += (size_t)n;
    }
    r->body[have] = '\0';
    return true;
}

static void handle(int fd)
{
    http_req_t *r = &s_req;
    if (!read_request(fd, r)) {
        return;
    }
    net_note_http_request();

    bool is_get  = (0 == strcmp(r->method, "GET"));
    bool is_post = (0 == strcmp(r->method, "POST"));
    const char *p = r->path;

    if (0 == strcmp(r->method, "OPTIONS")) {
        static const char cors[] =
            "HTTP/1.1 204 No Content\r\nAccess-Control-Allow-Origin: *\r\n"
            "Access-Control-Allow-Methods: GET, POST\r\n"
            "Access-Control-Allow-Headers: Content-Type\r\nConnection: close\r\n\r\n";
        (void)send_all(fd, cors, sizeof(cors) - 1U);
        return;
    }
    if (!is_get && !is_post) {
        send_err(fd, 405, "GET or POST only");
        return;
    }

    if ((0 == strcmp(p, "/")) || (0 == strcmp(p, "/index.html"))) {
        send_response_enc(fd, 200, "text/html; charset=utf-8", "Content-Encoding: gzip\r\nVary: Accept-Encoding\r\n",
                          web_page_html, web_page_html_len);
    } else if (0 == strcmp(p, "/api/vision/frame")) {
        api_vision_frame(fd);
    } else if (r->raw) {
        api_ai_model(fd, r);
    } else if (is_post && (0 == strcmp(p, "/api/ai/capture"))) {
        api_ai_capture(fd, r->query);
    } else if (0 == strcmp(p, "/favicon.ico")) {
        send_response(fd, 404, "text/plain", "", 0U);
    } else if (0 == strncmp(p, "/api/", 5)) {
        size_t len = 0U;
        int code = api_call(API_FROM_HTTP, is_post, p, r->query, r->body, s_resp, sizeof(s_resp), &len);
        send_response(fd, code, "application/json", s_resp, len);
    } else {
        send_err(fd, 404, "no such page");
    }
}

static void web_task(void *arg)
{
    (void)arg;

    /* lwIP's tcpip thread only exists once WCM has initialised; creating a
     * socket before that would block on an uninitialised mailbox. */
    while (!net_stack_ready()) {
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    int lfd = -1;
    while (lfd < 0) {
        lfd = lwip_socket(AF_INET, SOCK_STREAM, 0);
        if (lfd < 0) {
            continue;
        }
        int one = 1;
        (void)lwip_setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_family      = AF_INET;
        a.sin_port        = lwip_htons(WEB_SERVER_PORT);
        a.sin_addr.s_addr = lwip_htonl(INADDR_ANY);
        if ((lwip_bind(lfd, (struct sockaddr *)&a, sizeof(a)) < 0) || (lwip_listen(lfd, 4) < 0)) {
            (void)lwip_close(lfd);
            lfd = -1;
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
    printf("[WEB] listening on port %u\r\n", (unsigned)WEB_SERVER_PORT);

    for (;;) {
        struct sockaddr_in peer;
        socklen_t plen = sizeof(peer);
        int fd = lwip_accept(lfd, (struct sockaddr *)&peer, &plen);
        if (fd < 0) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        struct timeval tv = { .tv_sec = SOCK_TIMEOUT_MS / 1000, .tv_usec = 0 };
        (void)lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        (void)lwip_setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        handle(fd);
        (void)lwip_shutdown(fd, SHUT_RDWR);
        (void)lwip_close(fd);
    }
}

bool web_server_start(void)
{
    return (pdPASS == xTaskCreate(web_task, "web", WEB_TASK_STACK, NULL, WEB_TASK_PRIO, NULL));
}
