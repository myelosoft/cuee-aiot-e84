/* Host tests for Phase 1: api_form_*, rules (parse / eval / actions / json),
 * settings (debounce, retry, supersede), time formatting, saved-settings
 * restore and the new web endpoints. Built with ASan + UBSan. */
#include "../../proj_cm33_ns/services/rules.c"

#include <assert.h>
#include <time.h>
#define shm_write(dst, src, len) shm_publish((dst), (src), (len))

extern int g_led[2];
#include "cmd_router.h"
static char g_last_cm55[160];
/* drain the CM33 -> CM55 queue, keep the last command as "id arg0 arg1 text" */
static const char *last_cm55(void)
{
    app_cmd_t c;
    while (app_cmdq_pop(&app_shm()->to_cm55, &c)) {
        snprintf(g_last_cm55, sizeof g_last_cm55, "%u %u %ld %.*s", c.id, c.arg0, (long)c.arg1,
                 (int)sizeof(c.text), c.text);
    }
    return g_last_cm55;
}
extern char g_ev_rule[64], g_ev_text[300];
extern int g_ev_n;
extern int g_fail_writes, g_writes;
uint32_t test_settings_flush(void);

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECKS(a, b) do { checks++; if (strcmp((a), (b))) { fails++; printf("FAIL %s:%d  '%s' != '%s'\n", __FILE__, __LINE__, (a), (b)); } } while (0)

static char out[16384];
static int call(api_origin_t from, bool post, const char *path, const char *body)
{
    size_t n = 0;
    out[0] = 0;
    int c = api_call(from, post, path, NULL, body, out, sizeof(out), &n);
    out[n < sizeof(out) ? n : sizeof(out) - 1] = 0;
    return c;
}

static void save_json(const char *file, const char *s)
{
    FILE *f = fopen(file, "w");
    fputs(s, f);
    fclose(f);
}

/*--------------------------------------------------------------------------*/
static void test_form(void)
{
    char b[256], v[64];
    size_t n = 0;
    n = api_form_add(b, sizeof(b), n, "toast", "สวัสดี & a=b+c 100%");
    n = api_form_add(b, sizeof(b), n, "x", "");
    CHECK(strchr(b, ' ') == NULL);
    CHECK(api_form_get(b, "toast", v, sizeof(v)));
    CHECKS(v, "สวัสดี & a=b+c 100%");
    CHECK(api_form_get(b, "x", v, sizeof(v)) && v[0] == 0);
    CHECK(!api_form_get(b, "missing", v, sizeof(v)));
    CHECK(api_form_get("a=1&ab=2&b=3", "b", v, sizeof(v)) && !strcmp(v, "3"));   /* no prefix match */
    CHECK(api_form_get("a=hello+world", "a", v, sizeof(v)) && !strcmp(v, "hello world"));
    /* truncation must not split a %XX escape or overflow */
    char small[5];
    CHECK(api_form_get("a=%E0%B8%AA%E0%B8%A7", "a", small, sizeof(small)) || 1);
    CHECK(strlen(small) < sizeof(small));
    /* overflow of the output buffer */
    char tiny[12];
    size_t m = api_form_add(tiny, sizeof(tiny), 0, "toast", "this is far too long");
    CHECK(m < sizeof(tiny) && strlen(tiny) < sizeof(tiny));
    /* JSON payloads (MQTT) */
    CHECK(api_json_to_form("{\"i\":0,\"on\":true,\"toast\":\"ก & b\"}", b, sizeof(b)));
    CHECK(api_form_get(b, "toast", v, sizeof(v)) && !strcmp(v, "ก & b"));
    CHECK(api_form_get(b, "i", v, sizeof(v)) && !strcmp(v, "0"));
}

/*--------------------------------------------------------------------------*/
static void set_sensors(float temp, int presence, const char *vis, int score)
{
    app_shared_t *s = app_shm();
    shm_cm33_sensors_t a; memset(&a, 0, sizeof(a));
    a.valid = V33_SHT40 | V33_BMI270 | V33_POTS | V33_BUTTONS;
    a.temp_c = temp; a.humidity_pct = 55; a.acc[2] = 9.80665f; a.pot_raw[0] = 4095;
    shm_write(&s->s33, &a, sizeof(a));
    shm_cm55_sensors_t b; memset(&b, 0, sizeof(b));
    b.valid = V55_RADAR | V55_MIC; b.radar_presence = (uint8_t)presence; b.mic_dbfs = -40;
    shm_write(&s->s55, &b, sizeof(b));
    shm_vision_t v; memset(&v, 0, sizeof(v));
    v.state = VIS_STATE_RUNNING; v.mode = VIS_MODE_DETECT; v.n_det = vis ? 1 : 0;
    if (vis) { snprintf(v.det[0].label, sizeof(v.det[0].label), "%s", vis); v.det[0].score = (uint8_t)score; }
    shm_write(&s->vision, &v, sizeof(v));
    s->cm55_ready = 1;
}

static uint32_t tick(uint32_t t)
{
    static snap_t snap;
    static pending_t todo[RULES_MAX + 4U];
    take_snapshot(&snap);
    uint32_t nt = rules_eval(&snap, t, todo, RULES_MAX + 4U);
    for (uint32_t k = 0; k < nt; k++) run_action(todo[k].name, &todo[k].a, &snap);
    return nt;
}

static void test_fmt(void)
{
    char b[16];
    struct { float x; const char *s; } c[] = { {31.0f, "31"}, {27.44f, "27.4"}, {27.46f, "27.5"}, {-0.3f, "-0.3"},
                                              {-12.0f, "-12"}, {9.96f, "10"}, {-9.96f, "-10"}, {0.0f, "0"} };
    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
        val_t v = { true, c[i].x, "" };
        fmt_val(b, sizeof(b), V_TEMP, &v);
        CHECKS(b, c[i].s);
    }
    val_t bad = { false, 0, "" };
    fmt_val(b, sizeof(b), V_TEMP, &bad);
    CHECKS(b, "--");
}

static void test_utf8(void)
{
    /* 23-byte name made of Thai letters: must end on a whole character */
    CHECK(rules_set("name=%E0%B8%81%E0%B8%82%E0%B8%84%E0%B8%87%E0%B8%88%E0%B8%89%E0%B8%8A%E0%B8%8B&if=sw5&op=eq&v=1&a1=page&a1x=1", false) == NULL);
    CHECK(strlen(s_rules[0].name) == 21);       /* 7 letters x 3 bytes */
    char a[400] = "a1x=";
    for (int i = 0; i < 30; i++) strcat(a, "%E0%B8%81");
    char line[600];
    snprintf(line, sizeof line, "if=sw5&op=eq&v=1&a1=toast&%s", a);
    CHECK(rules_set(line, false) == NULL);
    CHECK(strlen(s_rules[0].act[0].arg) == 78);  /* 26 letters, not 79 bytes */
    /* the LCD path trims too */
    char t[200] = "";
    for (int i = 0; i < 40; i++) strcat(t, "\xE0\xB8\x81");
    last_cm55(); g_last_cm55[0] = 0;
    CHECK(cmd_to_cm55(37, 0, 0, t));
    last_cm55();
    const char *txt = strrchr(g_last_cm55, ' ') + 1;
    CHECK(strlen(txt) == 93);                    /* 31 letters in 95 bytes */
}

static void test_rules_parse(void)
{
    CHECK(rules_set("", false) == NULL && s_count == 0);
    CHECK(rules_set("# comment only\n\n", false) == NULL && s_count == 0);
    const char *ok =
        "name=hot&if=temp_c&op=gt&v=30&hold=2&cool=10&a1=led&a1x=i%3D0%26on%3D1&e1=led&e1x=i%3D0%26on%3D0\r\n"
        "name=person&if=vision_top&op=eq&v=person&a1=toast&a1x=%E0%B8%A1%E0%B8%B5%E0%B8%84%E0%B8%99+{vision_score}%25\n"
        "name=off&en=0&if=sw5&op=eq&v=1&a1=page&a1x=3\n";
    CHECK(rules_set(ok, false) == NULL);
    CHECK(s_count == 3);
    CHECKS(s_rules[0].name, "hot");
    CHECK(s_rules[0].c[0].op == OP_GT && s_rules[0].c[0].value == 30.0f && !s_rules[0].has2 && s_rules[0].hold_s == 2 && s_rules[0].cool_s == 10);
    CHECKS(s_rules[0].act[0].arg, "i=0&on=1");
    CHECK(s_rules[0].els.type == A_LED);
    CHECKS(s_rules[1].act[0].arg, "มีคน {vision_score}%");
    CHECK(!s_rules[2].en);

    struct { const char *line, *err; } bad[] = {
        { "if=nope&op=gt&v=1&a1=led&a1x=i=0", "unknown variable" },
        { "if=temp_c&op=bigger&v=1&a1=led", "op must be" },
        { "if=temp_c&op=gt&v=abc&a1=led", "v must be a number" },
        { "if=temp_c&op=gt&a1=led", "missing v=" },
        { "if=vision_top&op=gt&v=person&a1=led", "text compares" },
        { "if=temp_c&op=gt&v=1", "no action" },
        { "if=temp_c&op=gt&v=1&a1=explode", "unknown action" },
        { "op=gt&v=1&a1=led", "missing if=" },
        { "if=temp_c&op=gt&v=1&if2=hour&v2=3&a1=led", "missing op2=" },
        { "if=temp_c&op=gt&v=1&if2=bogus&op2=eq&v2=3&a1=led", "unknown variable" },
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        const char *e = rules_set(bad[i].line, false);
        CHECK(e != NULL && strstr(e, bad[i].err) != NULL);
        if (e && !strstr(e, bad[i].err)) printf("   got '%s'\n", e);
    }
    CHECK(s_count == 3);                       /* a failed set keeps the old rules */
    /* the error names the line */
    const char *e = rules_set("if=temp_c&op=gt&v=1&a1=led\n#x\nif=zzz&op=gt&v=1&a1=led", false);
    CHECK(e && strstr(e, "line 3"));
    /* 17 rules is one too many */
    static char many[17 * 40 + 1]; many[0] = 0;
    for (int i = 0; i < 17; i++) strcat(many, "if=temp_c&op=gt&v=1&a1=led&a1x=i=0\n");
    e = rules_set(many, false);
    CHECK(e && strstr(e, "at most 16"));
    /* a very long line */
    static char longl[700]; memset(longl, 'a', sizeof(longl) - 1); longl[sizeof(longl) - 1] = 0;
    e = rules_set(longl, false);
    CHECK(e && strstr(e, "too long"));
}

static void test_rules_eval(void)
{
    CHECK(rules_set(
        "name=hot&if=temp_c&op=gt&v=30&hold=2&cool=10&a1=led&a1x=i%3D0%26on%3D1&a2=mqtt&a2x=hot+{temp_c}&e1=led&e1x=i%3D0%26on%3D0\n"
        "name=person&if=vision_top&op=eq&v=person&a1=toast&a1x=%E0%B8%A1%E0%B8%B5%E0%B8%84%E0%B8%99+{vision_score}%25\n"
        "name=tilt&if=accel_g&op=gt&v=1.5&a1=rgb&a1x=mode%3D3\n", false) == NULL);
    g_led[0] = 0; g_ev_n = 0;
    uint32_t t = 1000;
    set_sensors(25, 0, NULL, 0);
    CHECK(tick(t) == 0);
    set_sensors(31, 0, NULL, 0);
    CHECK(tick(t += 250) == 0);                /* hold 2 s, counting from here */
    CHECK(tick(t += 1000) == 0);
    CHECK(tick(t += 750) == 0);                /* 1.75 s */
    CHECK(tick(t += 250) == 2);                /* 2 s: led + mqtt */
    CHECK(g_led[0] == 1);
    CHECK(g_ev_n == 1 && !strcmp(g_ev_rule, "hot"));
    CHECK(strstr(g_ev_text, "hot 31") != NULL);
    if (!strstr(g_ev_text, "hot 31")) printf("   event text '%s'\n", g_ev_text);
    CHECK(tick(t += 250) == 0);                /* fires once per rising edge */
    set_sensors(29, 0, NULL, 0);
    CHECK(tick(t += 250) == 1);                /* e1 */
    CHECK(g_led[0] == 0);
    set_sensors(31, 0, NULL, 0);               /* again within cool 10 s */
    tick(t += 250); tick(t += 2000);
    CHECK(g_led[0] == 0);
    t += 8000;
    CHECK(tick(t) == 2 && g_led[0] == 1);      /* cool-down passed */
    CHECK(s_rules[0].fires == 2);

    /* text variable + {var} expansion into a Thai toast through the LCD path */
    last_cm55(); g_last_cm55[0] = 0;
    set_sensors(25, 1, "person", 87);
    tick(t += 250);
    last_cm55();
    CHECK(strstr(g_last_cm55, "มีคน 87%") != NULL);
    if (!strstr(g_last_cm55, "มีคน 87%")) printf("   cm55 '%s'\n", g_last_cm55);

    /* missing sensor => condition false, never fires */
    app_shared_t *s = app_shm();
    shm_cm33_sensors_t a; shm_read(&s->s33, &a, sizeof(a)); a.valid = 0; a.temp_c = 99; shm_write(&s->s33, &a, sizeof(a));
    uint32_t before = s_rules[0].fires;
    tick(t += 5000); tick(t += 5000);
    CHECK(s_rules[0].fires == before);

    /* AND: hot AND someone there */
    CHECK(rules_set("name=both&if=temp_c&op=ge&v=30&if2=radar_presence&op2=eq&v2=1&a1=led&a1x=i%3D1%26on%3D1&e1=led&e1x=i%3D1%26on%3D0", false) == NULL);
    CHECK(s_rules[0].has2 && s_rules[0].c[1].var == V_PRESENCE);
    g_led[1] = 0;
    set_sensors(31, 0, NULL, 0); tick(t += 250); CHECK(g_led[1] == 0);    /* hot, nobody */
    set_sensors(25, 1, NULL, 0); tick(t += 250); CHECK(g_led[1] == 0);    /* someone, cool */
    set_sensors(31, 1, NULL, 0); tick(t += 250); CHECK(g_led[1] == 1);    /* both */
    set_sensors(31, 0, NULL, 0); tick(t += 250); CHECK(g_led[1] == 0);    /* one clears -> e1 */

    /* JSON for the page parses and carries live state */
    size_t n = rules_json(out, sizeof(out));
    CHECK(n > 0 && n < sizeof(out));
    save_json("/tmp/p1_rules.json", out);
    /* a buffer that is too small must not overflow */
    char small[64];
    size_t m = rules_json(small, sizeof(small));
    CHECK(m < sizeof(small));
}

/*--------------------------------------------------------------------------*/
static void test_settings(void)
{
    char b[128];
    g_ticks = 100000;
    CHECK(settings_put("demo", "a=1", 3));
    CHECK(settings_get("demo", b, sizeof(b)) == 3 && !strcmp(b, "a=1"));   /* queued value */
    CHECK(settings_pending() == 1);
    CHECK(test_settings_flush() == 0 && settings_pending() == 1);          /* debounce */
    g_ticks += 600;
    int w = g_writes;
    CHECK(test_settings_flush() == 0 && settings_pending() == 0 && g_writes == w + 1);
    CHECK(settings_get("demo", b, sizeof(b)) == 3 && !strcmp(b, "a=1"));   /* from "flash" */
    /* rapid changes coalesce into one write */
    w = g_writes;
    for (int i = 0; i < 20; i++) { char v[8]; int l = snprintf(v, sizeof v, "a=%d", i); settings_put("demo", v, (size_t)l); g_ticks += 50; }
    g_ticks += 600; test_settings_flush();
    CHECK(g_writes == w + 1);
    CHECK(settings_get("demo", b, sizeof(b)) > 0 && !strcmp(b, "a=19"));
    /* a failed write is retried, and is not lost */
    settings_put("demo", "a=retry", 7); g_ticks += 600;
    g_fail_writes = 1;
    CHECK(test_settings_flush() == 1000U);
    CHECK(settings_pending() == 1);
    g_ticks += 2100; test_settings_flush();
    CHECK(settings_get("demo", b, sizeof(b)) > 0 && !strcmp(b, "a=retry") && settings_pending() == 0);
    /* a newer put while the old write fails wins */
    settings_put("demo", "a=old", 5); g_ticks += 600;
    g_fail_writes = 1;
    /* simulate a put landing during the failed write: put after the slot is taken */
    test_settings_flush();                       /* old goes back to a slot */
    settings_put("demo", "a=new", 5);            /* replaces it in place */
    g_ticks += 2600; test_settings_flush();
    CHECK(settings_get("demo", b, sizeof(b)) > 0 && !strcmp(b, "a=new"));
    /* names */
    CHECK(!settings_put("Bad-Name", "x", 1));
    CHECK(!settings_put("", "x", 1));
    CHECK(!settings_put("way_too_long_name_x", "x", 1));
    /* delete */
    settings_erase("demo"); g_ticks += 600; test_settings_flush();
    CHECK(settings_get("demo", b, sizeof(b)) == -1);
    /* small buffer truncates safely */
    settings_put("big", "0123456789abcdef", 16); g_ticks += 600; test_settings_flush();
    char t4[5];
    CHECK(settings_get("big", t4, sizeof(t4)) == 4 && !strcmp(t4, "0123"));
}

/*--------------------------------------------------------------------------*/
static void test_time(void)
{
    char iso[40];
    CHECK(time_sync_config("bad host", 420) != NULL);
    CHECK(time_sync_config(NULL, 900) != NULL);
    CHECK(time_sync_config("time.google.com", -330) == NULL);
    CHECKS(time_sync_server(), "time.google.com");
    CHECK(time_sync_iso_local(iso, sizeof(iso)));
    CHECK(strlen(iso) == 25 && !strcmp(iso + 19, "-05:30"));
    time_local_t l;
    CHECK(time_sync_local(&l));
    time_t e = (time_t)time_sync_epoch();
    struct tm u; gmtime_r(&e, &u);
    int mins = (u.tm_hour * 60 + u.tm_min - 330 + 1440) % 1440;
    CHECK(l.hour * 60 + l.minute == mins);
    CHECK(time_sync_config(NULL, 420) == NULL);
    CHECK(time_sync_iso_local(iso, sizeof(iso)) && !strcmp(iso + 19, "+07:00"));
    char tiny[10];
    CHECK(!time_sync_iso_local(tiny, sizeof(tiny)));
    CHECK(!time_sync_valid());
}

/*--------------------------------------------------------------------------*/
static void test_api(void)
{
    /* rules over HTTP: saved; over MQTT / from a rule: refused */
    CHECK(call(API_FROM_HTTP, true, "/api/rules", "name=a&if=sw5&op=eq&v=1&a1=page&a1x=2\n") == 200);
    CHECK(call(API_FROM_MQTT, true, "/api/rules", "") == 403);
    CHECK(call(API_FROM_RULE, true, "/api/time", "tz=0") == 403);
    CHECK(call(API_FROM_MQTT, true, "/api/storage/format", "confirm=yes") == 403);
    CHECK(call(API_FROM_HTTP, true, "/api/rules", "if=zzz&op=gt&v=1&a1=led") == 400);
    CHECK(strstr(out, "unknown variable") != NULL);
    CHECK(call(API_FROM_HTTP, false, "/api/rules", NULL) == 200);
    save_json("/tmp/p1_api_rules.json", out);
    /* time */
    CHECK(call(API_FROM_HTTP, true, "/api/time", "server=th.pool.ntp.org&tz=420") == 200);
    CHECK(call(API_FROM_HTTP, true, "/api/time", "tz=5000") == 400);
    CHECK(call(API_FROM_HTTP, false, "/api/time", NULL) == 200);
    save_json("/tmp/p1_api_time.json", out);
    /* storage */
    CHECK(call(API_FROM_HTTP, false, "/api/storage", NULL) == 200);
    save_json("/tmp/p1_api_storage.json", out);
    CHECK(call(API_FROM_HTTP, true, "/api/storage/format", "") == 400);    /* needs confirm=yes */
    CHECK(call(API_FROM_HTTP, true, "/api/settings/reset", "confirm=no") == 400);
    /* telemetry and state stay valid JSON with the new fields */
    size_t n = api_telemetry(out, sizeof(out));
    out[n] = 0;
    save_json("/tmp/p1_tele.json", out);
    CHECK(call(API_FROM_HTTP, false, "/api/state", NULL) == 200);
    save_json("/tmp/p1_state.json", out);

    /* everything saved above comes back after a "reboot" */
    g_ticks += 600; test_settings_flush();
    CHECK(rules_set("", false) == NULL && s_count == 0);
    time_sync_config("pool.ntp.org", 0);
    api_load_saved();
    CHECK(s_count == 1 && !strcmp(s_rules[0].name, "a"));
    CHECKS(time_sync_server(), "th.pool.ntp.org");
    CHECK(time_sync_tz_min() == 420);
}

/*--------------------------------------------------------------------------*/
#include "ai_link.h"
#include "storage.h"
extern void (*g_delay_hook)(void);
static shm_ai_t s_fake;
static void fake_cm55(void)
{
    app_cmd_t c;
    while (app_cmdq_pop(&app_shm()->to_cm55, &c)) {
        if (c.id == CMD_AI_CAPTURE) {
            memset(ai_xbuf(), 0x11, 2400);
            s_fake.xb_status = 0; s_fake.xb_len = 2400; strcpy(s_fake.xb_msg, "ok"); s_fake.xb_done++;
        } else if (c.id == CMD_AI_LOAD) {
            bool ok = (0 == memcmp(ai_xbuf(), "CAI1", 4)) && (c.arg1 > 16);
            s_fake.xb_status = ok ? 0 : -2;
            strcpy(s_fake.xb_msg, ok ? "loaded" : "not a CAI1 model");
            s_fake.xb_done++;
            if (ok) s_fake.src[c.arg0].loaded = 1;
        } else if (c.id == CMD_AI_UNLOAD) {
            s_fake.src[c.arg0].loaded = 0;
        } else if (c.id == CMD_AI_THRESH) {
            s_fake.src[c.arg0].threshold = (uint8_t)c.arg1;
        }
    }
    shm_publish(&app_shm()->ai, &s_fake, sizeof(s_fake));
}

static void test_ai(void)
{
    char err[64];
    uint32_t len = 0;
    last_cm55();
    app_shm()->cm55_ready = 1;
    memset(&s_fake, 0, sizeof(s_fake));
    shm_publish(&app_shm()->ai, &s_fake, sizeof(s_fake));
    CHECK(ai_link_src("motion") == 0 && ai_link_src("2") == 2 && ai_link_src("x") == -1);
    CHECK(ai_link_lock(10));
    CHECK(!ai_link_capture(0, &len, err, sizeof(err)) && strstr(err, "not running"));
    g_delay_hook = fake_cm55;
    s_fake.alive = 1;
    fake_cm55();
    CHECK(ai_link_capture(0, &len, err, sizeof(err)) && len == 2400 && ai_xbuf()[100] == 0x11);
    memset(ai_xbuf(), 0, 300);
    memcpy(ai_xbuf(), "CAI1", 4);
    CHECK(ai_link_load(0, 300, true, err, sizeof(err)));
    char b[400];
    CHECK(storage_read("/cuee/ai_motion.cai", b, sizeof(b)) == 300 && !memcmp(b, "CAI1", 4));
    memcpy(ai_xbuf(), "XXXX", 4);
    CHECK(!ai_link_load(1, 300, true, err, sizeof(err)) && strstr(err, "CAI1"));
    CHECK(storage_read("/cuee/ai_sound.cai", b, sizeof(b)) < 0);      /* refused => not saved */
    ai_link_unlock();
    /* threshold: sent and remembered */
    CHECK(ai_link_threshold(0, 75));
    fake_cm55();
    CHECK(s_fake.src[0].threshold == 75);
    g_ticks += 600; test_settings_flush();
    CHECK(settings_get("ai_thr_0", b, sizeof(b)) > 0 && !strcmp(b, "75"));
    /* what the web page, telemetry and the rules see */
    s_fake.src[0].loaded = 1; s_fake.src[0].data_ok = 1; s_fake.src[0].n_labels = 2;
    s_fake.src[0].top = 1; s_fake.src[0].score = 93; s_fake.src[0].prob[0] = 7; s_fake.src[0].prob[1] = 93;
    s_fake.src[0].runs = 5; s_fake.src[0].infer_us = 310; strcpy(s_fake.src[0].name, "ท่าทาง \"v1\"");
    strcpy(s_fake.src[0].labels[0], "นิ่ง"); strcpy(s_fake.src[0].labels[1], "โบกมือ");
    fake_cm55();
    CHECK(call(API_FROM_HTTP, false, "/api/ai", NULL) == 200);
    save_json("/tmp/p1_ai.json", out);
    CHECK(call(API_FROM_MQTT, false, "/api/ai", NULL) == 200);              /* reading is fine */
    CHECK(call(API_FROM_MQTT, true, "/api/ai/unload", "src=motion") == 403);
    CHECK(call(API_FROM_HTTP, true, "/api/ai/threshold", "src=motion&thr=150") == 400);
    size_t n = api_telemetry(out, sizeof(out));
    out[n] = 0;
    save_json("/tmp/p1_tele_ai.json", out);
    CHECK(strstr(out, "\"ai_motion\":\"โบกมือ\",\"ai_motion_score\":93") != NULL);
    CHECK(strstr(out, "\"ai_sound\":null") != NULL);
    CHECK(rules_set("name=wave&if=ai_motion&op=eq&v=%E0%B9%82%E0%B8%9A%E0%B8%81%E0%B8%A1%E0%B8%B7%E0%B8%AD&a1=led&a1x=i%3D0%26on%3D1", false) == NULL);
    g_led[0] = 0;
    tick(g_ticks + 250); tick(g_ticks + 500);
    CHECK(g_led[0] == 1);
    s_fake.src[0].top = -1; fake_cm55();                              /* below threshold -> "?" */
    CHECK(rules_set("name=unsure&if=ai_motion&op=eq&v=?&a1=led&a1x=i%3D1%26on%3D1", false) == NULL);
    g_led[1] = 0;
    tick(g_ticks + 750);
    CHECK(g_led[1] == 1);
    CHECK(call(API_FROM_HTTP, true, "/api/ai/unload", "src=motion") == 200);
    fake_cm55();
    CHECK(storage_read("/cuee/ai_motion.cai", b, sizeof(b)) < 0 && s_fake.src[0].loaded == 0);
    g_delay_hook = NULL;
}

/*--------------------------------------------------------------------------*/
#include "modbus.h"
extern bool g_bus_echo, g_bus_noise, g_bus_silent;
extern uint16_t g_md02_in[3], g_md02_hold[0x103], g_s7_hold[16];
extern void (*g_take_hook)(void);
void test_mb_step(void);
bool test_mb_pending(void);
static void mb_hook(void) { static bool in; if (in || !test_mb_pending()) return; in = true; test_mb_step(); in = false; }
static void mb_run(uint32_t ms) { for (uint32_t i = 0; i < ms / 10U; i++) { g_ticks += 10; test_mb_step(); } }

static void test_mb_proto(void)
{
    /* the XY-MD02 manual's own frames */
    mb_req_t rq; memset(&rq, 0, sizeof(rq));
    rq.slave = 1; rq.fc = 4; rq.addr = 1; rq.count = 2;
    uint8_t f[MB_FRAME_MAX]; size_t exp = 0;
    size_t n = mb_build(&rq, f, sizeof(f), &exp);
    static const uint8_t want[] = { 0x01, 0x04, 0x00, 0x01, 0x00, 0x02, 0x20, 0x0B };
    CHECK(n == 8 && !memcmp(f, want, 8) && exp == 9);
    static const uint8_t ans[] = { 0x01, 0x04, 0x04, 0x01, 0x31, 0x02, 0x22, 0x2A, 0xCE };
    mb_res_t res;
    CHECK(mb_parse(&rq, ans, sizeof(ans), &res) == 0 && res.n == 2 && res.regs[0] == 305 && res.regs[1] == 546);
    uint8_t bad[sizeof(ans)]; memcpy(bad, ans, sizeof(ans)); bad[4] ^= 1;
    CHECK(mb_parse(&rq, bad, sizeof(bad), &res) == MB_E_CRC);
    CHECK(mb_parse(&rq, ans, 0, &res) == MB_E_TIMEOUT);
    CHECK(mb_parse(&rq, ans, 4, &res) == MB_E_SHORT);
    uint8_t ex[5] = { 0x01, 0x84, 0x02 }; uint16_t c = mb_crc16(ex, 3); ex[3] = c & 0xFF; ex[4] = c >> 8;
    CHECK(mb_parse(&rq, ex, 5, &res) == 2 && strstr(mb_err_text(2), "illegal data address"));
    uint8_t other[sizeof(ans)]; memcpy(other, ans, sizeof(ans)); other[0] = 2; c = mb_crc16(other, 7); other[7] = c & 0xFF; other[8] = c >> 8;
    CHECK(mb_parse(&rq, other, 9, &res) == MB_E_SLAVE);
    /* FC16, FC5, FC1 */
    rq.slave = 7; rq.fc = 16; rq.addr = 2; rq.count = 3; rq.values[0] = 1; rq.values[1] = 0xBEEF; rq.values[2] = 3;
    n = mb_build(&rq, f, sizeof(f), &exp);
    CHECK(n == 15 && f[6] == 6 && f[9] == 0xBE && f[10] == 0xEF && exp == 8);
    rq.fc = 5; rq.values[0] = 1; n = mb_build(&rq, f, sizeof(f), &exp);
    CHECK(n == 8 && f[4] == 0xFF && f[5] == 0);
    rq.fc = 3; rq.slave = 0; CHECK(mb_build(&rq, f, sizeof(f), &exp) == 0);   /* broadcast read: no */
    rq.fc = 3; rq.slave = 1; rq.count = 33; CHECK(mb_build(&rq, f, sizeof(f), &exp) == 0);
    rq.fc = 9; rq.count = 1; CHECK(mb_build(&rq, f, sizeof(f), &exp) == 0);
    /* decoding */
    double v; uint16_t r2[2];
    r2[0] = 0xFF9C; CHECK(mb_decode(MB_T_S16, r2, 1, &v) && v == -100.0);
    CHECK(mb_decode(MB_T_U16, r2, 1, &v) && v == 65436.0);
    r2[0] = 0x4060; r2[1] = 0x0000; CHECK(mb_decode(MB_T_F32, r2, 2, &v) && v == 3.5);
    r2[0] = 0x0000; r2[1] = 0x4060; CHECK(mb_decode(MB_T_F32SW, r2, 2, &v) && v == 3.5);
    r2[0] = 0x0001; r2[1] = 0x0002; CHECK(mb_decode(MB_T_U32, r2, 2, &v) && v == 65538.0);
    CHECK(mb_decode(MB_T_U32SW, r2, 2, &v) && v == 131073.0);
    r2[0] = 0xFFFF; r2[1] = 0xFFFE; CHECK(mb_decode(MB_T_S32, r2, 2, &v) && v == -2.0);
    r2[0] = 0x7FC0; r2[1] = 0; CHECK(!mb_decode(MB_T_F32, r2, 2, &v));             /* NaN refused */
    CHECK(!mb_decode(MB_T_U32, r2, 1, &v));
    char b[32];
    modbus_fmt_num(b, sizeof b, 30.5); CHECKS(b, "30.5");
    modbus_fmt_num(b, sizeof b, -0.25); CHECKS(b, "-0.25");
    modbus_fmt_num(b, sizeof b, 54.6000001); CHECKS(b, "54.6");
    modbus_fmt_num(b, sizeof b, 1999.9996); CHECKS(b, "2000");
    modbus_fmt_num(b, sizeof b, 0.0); CHECKS(b, "0");
}

static void test_modbus(void)
{
    /* points: errors name the line */
    CHECK(modbus_set_points("name=t&slave=0&fc=4&addr=1", false) && strstr(modbus_set_points("name=t&slave=0&fc=4&addr=1", false), "slave 1..247"));
    const char *e = modbus_set_points("# XY-MD02\nname=t&slave=1&fc=4&addr=1&type=s16&scale=0.1\nname=h&slave=1&fc=4&addr=zz", false);
    CHECK(e && strstr(e, "line 3") && strstr(e, "addr"));
    CHECK(modbus_set_points("name=x&slave=1&fc=3&addr=1&type=f64", false) != NULL);
    CHECK(modbus_set_points("name=x&slave=1&fc=7&addr=1", false) != NULL);
    CHECK(modbus_set_points("name=x&slave=1&fc=3&addr=1&scale=abc", false) != NULL);
    const char *pts =
        "name=temp&slave=1&fc=4&addr=0x0001&type=s16&scale=0.1&unit=%C2%B0C&every=2\r\n"
        "name=%E0%B8%84%E0%B8%A7%E0%B8%B2%E0%B8%A1%E0%B8%8A%E0%B8%B7%E0%B9%89%E0%B8%99%E0%B8%A1%E0%B8%B2%E0%B8%81&slave=1&fc=4&addr=2&type=u16&scale=0.1&unit=%25&every=2\n"
        "name=f&slave=7&fc=3&addr=10&type=f32&every=5\n"
        "name=coil&slave=7&fc=1&addr=2\n"
        "name=ghost&slave=9&fc=3&addr=0&every=3\n";
    CHECK(modbus_set_points(pts, true) == NULL && modbus_point_count() == 5);
    CHECK(strlen(modbus_point_name(1)) <= 15 && strlen(modbus_point_name(1)) % 3 == 0);   /* Thai cut on a whole letter */
    char text[1024];
    modbus_points_text(text, sizeof text);
    CHECK(modbus_set_points(text, false) == NULL && modbus_point_count() == 5);        /* round trip */
    /* port */
    CHECK(modbus_set_port("baud=300", false) != NULL);
    CHECK(modbus_set_port("parity=X", false) != NULL);
    CHECK(modbus_set_port("en=1&baud=9600&parity=N&stop=1&tmo=200", true) == NULL);
    g_s7_hold[10] = 0x4060; g_s7_hold[11] = 0;
    mb_run(6000);
    float v;
    CHECK(modbus_point_value(0, &v) && v > 30.49f && v < 30.51f);
    CHECK(modbus_point_value(1, &v) && v > 54.59f && v < 54.61f);
    CHECK(modbus_point_value(2, &v) && v == 3.5f);
    CHECK(modbus_point_value(3, &v) && v == 1.0f);                     /* coil 2 of 0x55 is on */
    CHECK(!modbus_point_value(4, &v));                                 /* slave 9: nobody */
    /* telemetry + rules */
    size_t n = api_telemetry(out, sizeof(out)); out[n] = 0;
    save_json("/tmp/p1_tele_mb.json", out);
    CHECK(strstr(out, "\"mb\":{\"temp\":30.5,") != NULL && strstr(out, "\"ghost\":null") != NULL);
    CHECK(rules_set("name=hot&if=mb1&op=gt&v=30&a1=led&a1x=i%3D0%26on%3D1", false) == NULL);
    g_led[0] = 0; tick(g_ticks + 250);
    CHECK(g_led[0] == 1);
    CHECK(call(API_FROM_HTTP, false, "/api/rules", NULL) == 200 && strstr(out, "Modbus: temp"));
    /* the page's JSON */
    CHECK(call(API_FROM_HTTP, false, "/api/modbus", NULL) == 200);
    save_json("/tmp/p1_modbus.json", out);
    CHECK(strstr(out, "\"echo\":true") && strstr(out, "exception") && strstr(out, "\"log\":[{"));
    /* faults */
    g_bus_noise = true; mb_run(3000); g_bus_noise = false;
    CHECK(call(API_FROM_HTTP, false, "/api/modbus", NULL) == 200 && strstr(out, "bad CRC"));
    g_bus_echo = false; mb_run(3000);
    CHECK(call(API_FROM_HTTP, false, "/api/modbus", NULL) == 200 && strstr(out, "SW14") && strstr(out, "\"echo\":false"));
    g_bus_echo = true;
    g_bus_silent = true; mb_run(20000); g_bus_silent = false;
    CHECK(!modbus_point_value(0, &v));                                 /* stale after 3 x 2 s + 5 s */
    mb_run(3000);
    CHECK(modbus_point_value(0, &v));                                  /* and back */
    /* request tool (runs between polls) */
    g_take_hook = mb_hook;
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/request", "slave=1&fc=3&addr=0x0101&count=2") == 200);
    CHECK(strstr(out, "\"ok\":true") && strstr(out, "\"tx\":\"01 03 01 01 00 02 94 37\""));
    if (!strstr(out, "94 37")) printf("   request: %s\n", out);
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/request", "slave=1&fc=4&addr=7&count=1") == 200 && strstr(out, "illegal data address"));
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/request", "slave=1&fc=8&addr=0") == 400);
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/request", "slave=1&fc=3&addr=0&count=40") == 400);
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/write", "slave=1&addr=0x0102&value=2") == 200 && g_md02_hold[0x102] == 2);
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/write", "slave=7&fc=16&addr=0&values=11,22,33") == 200 && g_s7_hold[2] == 33);
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/write", "slave=0&addr=0x0101&value=5") == 200 && g_md02_hold[0x101] == 5);  /* broadcast */
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/write", "slave=1&fc=3&addr=0") == 400);       /* writes only */
    /* who may do what */
    CHECK(call(API_FROM_MQTT, false, "/api/modbus", NULL) == 200);
    CHECK(call(API_FROM_MQTT, true, "/api/modbus", "en=0") == 403);
    CHECK(call(API_FROM_MQTT, true, "/api/modbus/request", "slave=1&fc=3&addr=0x101") == 403);
    CHECK(call(API_FROM_MQTT, true, "/api/modbus/write", "slave=1&addr=0x0102&value=1") == 403);
    CHECK(call(API_FROM_HTTP, true, "/api/modbus", "mqttw=1") == 200);
    CHECK(call(API_FROM_MQTT, true, "/api/modbus/write", "slave=1&addr=0x0102&value=1") == 200 && g_md02_hold[0x102] == 1);
    CHECK(rules_set("name=w&if=mb1&op=gt&v=0&a1=modbus&a1x=slave%3D7%26fc%3D16%26addr%3D5%26values%3D77", false) == NULL);
    tick(g_ticks + 250);
    CHECK(g_s7_hold[5] == 77);                                          /* written by a rule */
    if (g_s7_hold[5] != 77) { call(API_FROM_HTTP, false, "/api/rules", NULL); printf("   rules: %.300s\n", out); }
    /* scan */
    CHECK(call(API_FROM_HTTP, true, "/api/modbus/scan", "from=1&to=10&fc=3&addr=0x0101") == 200);
    g_take_hook = NULL;
    mb_run(2000);
    CHECK(call(API_FROM_HTTP, false, "/api/modbus", NULL) == 200);
    save_json("/tmp/p1_modbus_scan.json", out);
    if (!strstr(out, "\"running\":false")) printf("   scan: %.200s\n", strstr(out, "\"scan\""));
    CHECK(strstr(out, "\"running\":false") && strstr(out, "{\"slave\":1,\"answer\":\"ok\"}") && strstr(out, "{\"slave\":7,\"answer\":\"exception 2"));
    /* restart: everything comes back from flash */
    g_ticks += 600; test_settings_flush();
    CHECK(modbus_set_points("", false) == NULL && modbus_point_count() == 0);
    CHECK(modbus_set_port("en=0&baud=19200", false) == NULL);
    api_load_saved();
    CHECK(modbus_point_count() == 5);
    CHECK(call(API_FROM_HTTP, false, "/api/modbus", NULL) == 200 && strstr(out, "\"baud\":9600") && strstr(out, "\"en\":true"));
    /* worst case page JSON must fit the web server's 6 KB answer buffer */
    {
        static char many[16 * 120];
        many[0] = 0;
        for (int i = 0; i < 16; i++) {
            char l[120];
            snprintf(l, sizeof l, "name=point_name_%02d&slave=%d&fc=3&addr=%d&type=f32sw&scale=0.001&unit=kWh_abc&every=1\n", i, (i % 2) ? 7 : 9, 10);
            strcat(many, l);
        }
        CHECK(modbus_set_points(many, false) == NULL);
        mb_run(5000);
        CHECK(call(API_FROM_HTTP, false, "/api/modbus", NULL) == 200);
        printf("   /api/modbus worst case: %zu bytes\n", strlen(out));
        CHECK(strlen(out) < 6000);
        CHECK(modbus_set_points(text, false) == NULL);
    }
    /* off: port closes, values go null */
    CHECK(call(API_FROM_HTTP, true, "/api/modbus", "en=0") == 200);
    mb_run(50);
    CHECK(!modbus_point_value(0, &v));
}

int main(void)
{
    setenv("TZ", "UTC", 1);
    tzset();
    g_ticks = 5000;
    app_shm()->magic = APP_SHARED_MAGIC;
    app_shm()->version = APP_SHARED_VERSION;
    api_init();
    CHECK(cmd_router_start());
    CHECK(settings_start());
    CHECK(rules_start());
    CHECK(time_sync_start());
    CHECK(ai_link_start());
    CHECK(modbus_start());
    test_form();
    test_fmt();
    test_utf8();
    test_rules_parse();
    test_rules_eval();
    test_settings();
    test_time();
    test_api();
    test_ai();
    test_mb_proto();
    test_modbus();
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
