/* The AP's HTTP API on the host, for check_openapi.py: reads commands on stdin and
 * runs them through the same esl_api_handle() the AP uses.
 *
 *   REQ <method> <uri> <auth|-> <len>\n<len bytes body>   ->  <status> <len>\n<body>\n
 *   POLL <mac> <model> <layout_ver|-> <shown_content_id>  ->  OK\n
 *   TIME <ms since boot>                                  ->  OK\n
 *
 * <auth> is the whole Authorization value with spaces as '+', '-' for none. POLL makes
 * the tag poll as firmware with settings would, with (images 1) or without SPI flash;
 * a shown id equal to its content_id counts as that content's image. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esl_api.h"
#include "esl_clock.h"
#include "esl_text.h"

#define CAP 8

static esl_store_t st;
static esl_layouts_t layouts;
static esl_notify_t notify = {"http://192.168.1.10:8123/api/webhook/openesl", NULL, NULL}; /* "notify" in a batch needs one */

/* A WiFi side that only remembers what it was given. */
static esl_wifi_status_t wifi = {.mode = ESL_WIFI_SETUP, .setup_ssid = "openesl-1A2B", .setup_ip = "192.168.4.1",
                                 .scan_count = 1, .scan = {"Butikken"}, .scan_rssi = {-58}, .token_set = true,
                                 .hostname = "openesl"};

static void wifi_status(void *ctx, esl_wifi_status_t *out)
{
    (void)ctx;
    *out = wifi;
}

static int wifi_set(void *ctx, const char *ssid, const char *pass)
{
    (void)ctx;
    (void)pass;
    strcpy(wifi.ssid, ssid);
    wifi.mode = ssid[0] ? ESL_WIFI_STA_SETUP : ESL_WIFI_SETUP;
    return 0;
}

/* Takes the token but keeps answering to "s3cret", so the later checks still get in */
static int wifi_set_token(void *ctx, const char *token)
{
    (void)ctx;
    (void)token;
    return 0;
}

static int wifi_set_hostname(void *ctx, const char *name)
{
    (void)ctx;
    strcpy(wifi.hostname, name);
    return 0;
}

static const esl_wifi_ops_t wifi_ops = {NULL, wifi_status, wifi_set, wifi_set_token, NULL, wifi_set_hostname};

/* Scheduled content kept in RAM */
static esl_sched_entry_t sched_e[CAP];
static esl_sched_t sched;
static uint8_t blobs[CAP][ESL_SCHED_BLOB_MAX];
static size_t blob_len[CAP];

static void blob_save(void *ctx, unsigned slot, const uint8_t *b, size_t len)
{
    (void)ctx;
    memcpy(blobs[slot], b, len);
    blob_len[slot] = len;
}

static bool blob_load(void *ctx, unsigned slot, uint8_t *b, size_t *len)
{
    (void)ctx;
    if (!blob_len[slot] || blob_len[slot] > *len)
        return false;
    memcpy(b, blobs[slot], blob_len[slot]);
    *len = blob_len[slot];
    return true;
}

static void blob_erase(void *ctx, unsigned slot)
{
    (void)ctx;
    blob_len[slot] = 0;
}

/* Tag firmware store in RAM */
static uint8_t fw_mem[ESL_MODEL_COUNT - 1][ESL_TAGFW_SLOT];
static esl_tagfw_t tagfw;

static bool fw_erase(void *ctx, uint8_t model)
{
    (void)ctx;
    memset(fw_mem[model - 1], 0xFF, ESL_TAGFW_SLOT);
    return true;
}

static bool fw_write(void *ctx, uint8_t model, uint32_t off, const void *d, size_t n)
{
    (void)ctx;
    if (off + n > ESL_TAGFW_SLOT)
        return false;
    memcpy(fw_mem[model - 1] + off, d, n);
    return true;
}

static bool fw_read(void *ctx, uint8_t model, uint32_t off, void *d, size_t n)
{
    (void)ctx;
    if (off + n > ESL_TAGFW_SLOT)
        return false;
    memcpy(d, fw_mem[model - 1] + off, n);
    return true;
}

static const esl_tagfw_ops_t fw_ops = {NULL, NULL, NULL, fw_erase, fw_write, fw_read, NULL, NULL};

/* Pictures (PUT /api/tags/{mac}/image), one per slot */
static uint8_t img_mem[CAP][16384];
static size_t img_len[CAP];

static bool img_save(void *ctx, unsigned slot, const uint8_t *data, size_t len)
{
    (void)ctx;
    if (slot >= CAP || len > sizeof(img_mem[0]))
        return false;
    if (data)
        memcpy(img_mem[slot], data, len);
    img_len[slot] = data ? len : 0;
    return true;
}

static size_t img_load(void *ctx, unsigned slot, uint8_t *buf, size_t cap)
{
    (void)ctx;
    if (slot >= CAP || !img_len[slot] || img_len[slot] > cap)
        return 0;
    memcpy(buf, img_mem[slot], img_len[slot]);
    return img_len[slot];
}

/* the AP's clock, as store_nvs.c gives it: night mode and the update window need it (#415) */
static uint32_t unix_now(void *ctx)
{
    (void)ctx;
    return 1792065600u; /* as the schedule's below */
}

static const esl_store_ops_t store_ops = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, unix_now,
                                          NULL, NULL, NULL, NULL, img_save, img_load, NULL, NULL};

static const esl_sched_ops_t sched_ops = {NULL, NULL, NULL, blob_save, blob_load, blob_erase, NULL};

/* A SoluM remote whose radio can visit channel 11; main() lets it hear one press */
static esl_remote_t remote = {.can_listen = true, .boot = 2817364121u};

/* The clock settings as on the AP (main/sched.c): ntp "" goes back to the built-in server */
static esl_clock_cfg_t clock_cfg = {"pool.ntp.org", "", "pool.ntp.org", &clock_cfg, NULL, NULL, ""};

static void clock_set(void *ctx, const char *ntp, const char *tz)
{
    esl_clock_cfg_t *c = ctx;
    if (ntp)
        snprintf(c->ntp, sizeof(c->ntp), "%s", ntp[0] ? ntp : c->builtin_ntp);
    if (tz)
        snprintf(c->tz, sizeof(c->tz), "%s", tz);
}

static void lang_set(void *ctx, const char *lang)
{
    esl_clock_cfg_t *c = ctx;
    int l = esl_lang_parse(lang, strlen(lang));
    snprintf(c->lang, sizeof(c->lang), "%s", lang);
    esl_clock_set_lang(l < 0 ? ESL_LANG_EN : (uint8_t)l);
    esl_number_set_point(l == ESL_LANG_EN);
}

static esl_radio_link_t links[ESL_STORE_RADIOS] = {
    {.up = true, .ip = 0xC0A803F9, .seen_ms = 500, .ver = 1000, .id = 0xF0F5BDFFFE01ull},
    {.id = 0xF0F5BDFFFE02ull, .channel = 15},
};

/* DELETE /api/radios/{id}: the example radio is known and not connected (and gone once
   forgotten); the first is connected */
static int forget_radio(void *ctx, uint64_t id)
{
    (void)ctx;
    for (unsigned i = 0; i < ESL_STORE_RADIOS; i++) {
        if (!id || links[i].id != id)
            continue;
        if (links[i].up)
            return 409;
        links[i].id = 0;
        return 0;
    }
    return 404;
}

static bool apid_set_id(void *ctx, uint32_t id, uint32_t prev) { (void)ctx; (void)id; (void)prev; return true; }
static void apid_set_adopt(void *ctx, bool all, uint32_t id) { (void)ctx; (void)all; (void)id; }

static int led_queue(uint64_t mac, uint8_t model, const esl_push_led_t *led)
{
    (void)mac;
    (void)model;
    (void)led;
    return ESL_API_LED_QUEUED;
}

int main(void)
{
    static char resp[ESL_API_RESP_SIZE(CAP)];
    static char body[ESL_API_MAX_BODY + 64];
    esl_api_t api = {&st, "s3cret", "0.1.0", &layouts, "poweron", &wifi_ops, &sched, &notify, NULL, &tagfw, NULL, NULL, NULL, NULL, &clock_cfg, true, NULL, NULL, 0, NULL, NULL, &remote, NULL, NULL, NULL, NULL};
    api.led = led_queue; /* POST /api/tags/{mac}/led, as on an AP with Bluetooth */
    static esl_api_changes_t changes = {.boot = 0x5eed0001};
    api.changes = &changes; /* GET /api/tags?since= */
    static esl_jobs_t jobs; /* a job per batch (#421): the batch examples make jobs 1, 2, ... */
    esl_jobs_init(&jobs, 1, ESL_JOBS_MAX * ESL_JOB_TAGS_MAX);
    api.jobs = &jobs;
    static esl_tx_power_t tx_power = {20, 20, NULL, NULL};
    api.tx_power = &tx_power; /* "tx_power" in /api/config, as on a C6 */
    static const uint8_t press[12] = {0x41, 0x88, 0x05, 0xFF, 0xFF, 0xFF, 0xFF, 0xEF, 0xBE, 0x19, 0x02, 0x00};
    esl_remote_frame(&remote, press, sizeof(press), -61, 0, NULL);
    clock_cfg.set = clock_set;
    clock_cfg.set_lang = lang_set; /* "lang" in /api/config */
    static const esl_link_stats_t radio_stats = {.polls = 12, .blocks = 340, .tx_failed = 1, .slow = 2, .worst_us = 6100};
    api.radio_stats = &radio_stats; /* "replies" in GET /api/tags, as on a C6 */
    /* radios over WiFi, as on an S3 with C6 radios (docs/ap-netradio.md): one connected on the
       AP's channel, one gone (forget it: the spec's example id) */
    api.link = &links[0];
    api.links = links;
    api.n_links = ESL_STORE_RADIOS;
    static const esl_radio_ops_t radio_ops = {NULL, forget_radio};
    api.radio_ops = &radio_ops;
    static esl_sources_t sources;   /* data sources, as on an S3: kept in RAM, never fetched */
    esl_sources_init(&sources, NULL);
    api.sources = &sources;
    static esl_apid_cfg_t apid = {0, apid_set_id, apid_set_adopt, NULL};
    api.apid = &apid; /* "ap_id" and "adopt" in /api/config (#390) */
    esl_store_set_ap_id(&st, 0x1A2B3C4Dul);
    uint64_t now_ms = 1000;
    char line[512];

    esl_store_free(&st);
    esl_store_init(&st, CAP, &store_ops, 0);
    esl_layouts_init(&layouts, NULL);
    memset(fw_mem, 0xFF, sizeof(fw_mem));
    esl_tagfw_init(&tagfw, &fw_ops);
    esl_sched_init(&sched, sched_e, CAP, &sched_ops);
    /* 2026-10-15 12:00 UTC, so the examples with "at" (later times) are scheduled */
    esl_sched_set_time(&sched, 1792065600u, now_ms, ESL_TIME_NTP);

    while (fgets(line, sizeof(line), stdin)) {
        char method[16], uri[256], auth[128], mac_s[32];
        unsigned long len;
        unsigned model, images;
        uint32_t shown;
        unsigned long long t;

        if (sscanf(line, "REQ %15s %255s %127s %lu", method, uri, auth, &len) == 4) {
            if (len > sizeof(body) || fread(body, 1, len, stdin) != len)
                return 1;
            for (char *p = auth; *p; p++)
                if (*p == '+')
                    *p = ' ';
            esl_sb_t out;
            esl_sb_init(&out, resp, sizeof(resp));
            int status = esl_api_handle(&api, method, uri, strcmp(auth, "-") ? auth : NULL, len ? body : NULL,
                                        len, now_ms, &out);
            printf("%d %u\n", status, (unsigned)out.len);
            fwrite(out.buf, 1, out.len, stdout);
            putchar('\n');
        } else if (sscanf(line, "POLL %31s %u %u %" SCNu32, mac_s, &model, &images, &shown) == 4) {
            uint64_t mac;
            if (!esl_mac_parse(mac_s, strlen(mac_s), &mac))
                return 1;
            uint8_t reply[ESL_MAX_PAYLOAD];
            esl_layout_env_t env;
            esl_tag_t t;
            if (images && shown && esl_store_get(&st, mac, &t) && t.has_content && t.content_id == shown)
                esl_store_image_known(&st, mac, shown, 0, shown);
            esl_poll_t p = {2, 2950, shown, images ? ESL_POLL_F_IMAGE | ESL_POLL_F_IMG_RLE : 0, (uint8_t)model,
                            true, 0, true, 0xC4, 108, 1, ESL_POLL_LF_RETRY, false, 0};
            esl_layouts_env(&layouts, (uint8_t)model, &env);
            esl_store_on_poll(&st, mac, &p, -61, now_ms, &env, reply);
            puts("OK");
        } else if (sscanf(line, "TIME %llu", &t) == 1) {
            now_ms = t;
            puts("OK");
        } else {
            return 1;
        }
        fflush(stdout);
    }
    return 0;
}
