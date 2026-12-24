/* main.c - openesl-ap: options, start-up, and the radio loop, which answers every frame
 * with esl_link_handle() as ap/main/radio.c does on the C6 and ticks the scheduler. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "ap.h"
#include "esl_clock.h"
#include "esl_radio.h"
#include "esl_solum_stock.h"

#ifndef OPENESL_VERSION
#define OPENESL_VERSION "dev"
#endif

ap_t ap;
int ap_verbose;
static volatile sig_atomic_t stop;
static volatile sig_atomic_t restart; /* an update is in place: exit 75 */

#define EXIT_RESTART 75 /* EX_TEMPFAIL: openesl-ap-run and the service unit start it again */

static const radio_backend_t *const backends[] = {&radio_sim, &radio_coproc, &radio_spimodem, &radio_none, NULL};

/* ---- clock and log ---- */

int64_t ap_clock_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static int64_t start_us;

uint64_t ap_now_ms(void)
{
    return (uint64_t)(ap_clock_us() - start_us) / 1000;
}

static void vlog(const char *fmt, va_list ap_)
{
    struct timespec ts;
    struct tm tm;
    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm);
    fprintf(stderr, "%02d:%02d:%02d.%03ld ", tm.tm_hour, tm.tm_min, tm.tm_sec, ts.tv_nsec / 1000000);
    vfprintf(stderr, fmt, ap_);
    fputc('\n', stderr);
}

void ap_log(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    vlog(fmt, a);
    va_end(a);
}

void ap_debug(const char *fmt, ...)
{
    va_list a;
    if (!ap_verbose)
        return;
    va_start(a, fmt);
    vlog(fmt, a);
    va_end(a);
}

/* ---- options ---- */

typedef struct {
    char data[256];
    char listen[128];
    char radio[256];
    char token[ESL_API_MAX_TOKENS];
    unsigned channel;
    unsigned pan;
    unsigned next_poll_s;
    unsigned max_tags;
    char netradio[128];
    unsigned solum_stock_pan; /* 0: off */
    char solum_stock_gw[32];
    char solum_stock_radio[256]; /* "": they share the AP's own radio */
    unsigned solum_stock_channel;
    char ble[16];             /* "": off */
    char ble_tag[24];
    unsigned ble_auto_add;
} opts_t;

static void usage(FILE *f)
{
    fprintf(f,
            "usage: openesl-ap [options]\n"
            "  --data DIR        where the AP keeps its tags, layouts and settings (/var/lib/openesl)\n"
            "  --listen ADDR     HTTP API and dashboard, [host]:port (:80)\n"
            "  --radio SPEC      the AP's own 802.15.4 radio (sim, or none with --netradio):\n");
    for (const radio_backend_t *const *b = backends; *b; b++)
        fprintf(f, "                      %s\n", (*b)->help);
    fprintf(f,
            "  --netradio ADDR   also take network radios (C6 boards with ap/netradio/) on [host:]port,\n"
            "                    each on a channel of its own; 4553 is the port they look for. With\n"
            "                    --radio none the first is on the AP's channel\n"
            "  --channel N       built-in channel 11-26 (25); the API can move the AP to another\n"
            "  --pan HEX         PAN id (4553)\n"
            "  --solum-stock-pan HEX  also serve SoluM tags on their original firmware, on their PAN\n"
            "                    (1234 as they come), next to the openESL tags: the radio needs a second\n"
            "                    PAN (a C6 on USB with radio firmware 1.0.1 or later); on an SPI modem,\n"
            "                    --pan set to it, and then only those tags.\n"
            "                    Both kinds share the channel, which has to be 20 for them (off)\n"
            "  --solum-stock-radio SPEC  a radio of their own instead (uart:DEVICE, a C6 on USB with\n"
            "                    radio firmware 1.0.1 or later), on --solum-stock-channel, so the\n"
            "                    openESL tags stay where they are; not the same kind as --radio\n"
            "  --solum-stock-channel N  that radio's channel (20, where they look)\n"
            "  --solum-stock-gw MAC  the gateway address those tags were attached to (default: one made at\n"
            "                    the first start, kept in DIR/solum-stock-gw)\n"
            "  --ble hciN        also serve Bluetooth tags with their maker's firmware (Gicisky 2.9\" BWRY)\n"
            "                    on that adapter; needs root or cap_net_raw,cap_net_admin (off)\n"
            "  --ble-tag MAC     a Bluetooth tag to add at the start (AA:BB:CC:DD:EE:FF)\n"
            "  --ble-auto-add 0  do not add every Gicisky tag the scan hears (1)\n"
            "  --token TOKEN     API token (default: made at the first start, kept in DIR/token)\n"
            "  --next-poll S     default poll interval sent to tags, 0 = the tag keeps its own (0)\n"
            "  --max-tags N      (%d)\n"
            "  --config FILE     read options from FILE first: one \"name = value\" per line, # comments\n"
            "  -v, --verbose     log every request and frame\n"
            "  --version\n",
            AP_MAX_TAGS);
}

static bool num(unsigned *out, const char *val, int base, unsigned lo, unsigned hi)
{
    char *end;
    unsigned long v = strtoul(val, &end, base);
    if (!*val || *end || v < lo || v > hi)
        return false;
    *out = (unsigned)v;
    return true;
}

static bool set_opt(opts_t *o, const char *name, const char *val)
{
#define STR(field) snprintf(o->field, sizeof(o->field), "%s", val), true
#define NUM(field, base, lo, hi) num(&o->field, val, base, lo, hi)
    if (!strcmp(name, "data"))
        return STR(data);
    if (!strcmp(name, "listen"))
        return STR(listen);
    if (!strcmp(name, "radio"))
        return STR(radio);
    if (!strcmp(name, "token"))
        return STR(token);
    if (!strcmp(name, "netradio"))
        return STR(netradio);
    if (!strcmp(name, "channel"))
        return NUM(channel, 10, 11, 26);
    if (!strcmp(name, "pan"))
        return NUM(pan, 16, 0, 0xFFFE);
    if (!strcmp(name, "solum-stock-pan"))
        return NUM(solum_stock_pan, 16, 1, 0xFFFE);
    if (!strcmp(name, "solum-stock-gw"))
        return STR(solum_stock_gw);
    if (!strcmp(name, "solum-stock-radio"))
        return STR(solum_stock_radio);
    if (!strcmp(name, "solum-stock-channel"))
        return NUM(solum_stock_channel, 10, 11, 26);
    if (!strcmp(name, "ble"))
        return STR(ble);
    if (!strcmp(name, "ble-tag"))
        return STR(ble_tag);
    if (!strcmp(name, "ble-auto-add"))
        return NUM(ble_auto_add, 10, 0, 1);
    if (!strcmp(name, "next-poll"))
        return NUM(next_poll_s, 10, 0, 3600);
    if (!strcmp(name, "max-tags"))
        return NUM(max_tags, 10, 1, AP_MAX_TAGS);
    if (!strcmp(name, "verbose"))
        return ap_verbose = val[0] && strcmp(val, "0") && strcmp(val, "false"), true;
#undef STR
#undef NUM
    return false;
}

static bool read_config(opts_t *o, const char *file)
{
    FILE *f = fopen(file, "r");
    char line[1200];
    unsigned n = 0;
    if (!f) {
        fprintf(stderr, "openesl-ap: %s: %s\n", file, strerror(errno));
        return false;
    }
    while (fgets(line, sizeof(line), f)) {
        n++;
        char *s = line + strspn(line, " \t");
        if (*s == '#' || *s == '\n' || !*s)
            continue;
        char *eq = strchr(s, '=');
        if (!eq) {
            fprintf(stderr, "openesl-ap: %s:%u: no \"=\"\n", file, n);
            fclose(f);
            return false;
        }
        char *name = s, *val = eq + 1, *e = eq;
        while (e > name && (e[-1] == ' ' || e[-1] == '\t'))
            e--;
        *e = 0;
        val += strspn(val, " \t");
        val[strcspn(val, "\r\n")] = 0;
        for (e = val + strlen(val); e > val && (e[-1] == ' ' || e[-1] == '\t');)
            *--e = 0;
        if (!set_opt(o, name, val)) {
            fprintf(stderr, "openesl-ap: %s:%u: bad option %s = %s\n", file, n, name, val);
            fclose(f);
            return false;
        }
    }
    fclose(f);
    return true;
}

static int parse_args(opts_t *o, int argc, char **argv)
{
    /* --config first, so the command line wins over the file */
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--config")) {
            if (i + 1 >= argc || !read_config(o, argv[i + 1]))
                return 2;
        }
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
            usage(stdout);
            exit(0);
        }
        if (!strcmp(a, "--version")) {
            printf("openesl-ap %s\n", OPENESL_VERSION);
            exit(0);
        }
        if (!strcmp(a, "-v") || !strcmp(a, "--verbose")) {
            ap_verbose = 1;
            continue;
        }
        if (strncmp(a, "--", 2) != 0 || i + 1 >= argc) {
            usage(stderr);
            return 2;
        }
        if (!strcmp(a, "--config")) {
            i++;
            continue;
        }
        if (!set_opt(o, a + 2, argv[i + 1])) {
            fprintf(stderr, "openesl-ap: bad option %s %s\n", a, argv[i + 1]);
            return 2;
        }
        i++;
    }
    return 0;
}

/* The API token: --token, or the one kept in the data directory, made at the first start */
static bool load_token(opts_t *o)
{
    char path[300];
    if (o->token[0])
        return true;
    snprintf(path, sizeof(path), "%s/token", o->data);
    FILE *f = fopen(path, "r");
    if (f) {
        bool ok = fgets(o->token, sizeof(o->token), f) != NULL;
        fclose(f);
        o->token[strcspn(o->token, "\r\n")] = 0;
        if (ok && o->token[0])
            return true;
    }
    uint8_t rnd[16];
    FILE *r = fopen("/dev/urandom", "rb");
    bool ok = r && fread(rnd, sizeof(rnd), 1, r) == 1;
    if (r)
        fclose(r);
    if (!ok) {
        fprintf(stderr, "openesl-ap: no random bytes for a token: give one with --token\n");
        return false;
    }
    for (size_t i = 0; i < sizeof(rnd); i++)
        snprintf(o->token + 2 * i, 3, "%02x", rnd[i]);
    /* readable by this user only from the start */
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    f = fd >= 0 ? fdopen(fd, "w") : NULL;
    if (!f || fprintf(f, "%s\n", o->token) < 0 || fclose(f) != 0) {
        fprintf(stderr, "openesl-ap: cannot write %s: %s\n", path, strerror(errno));
        if (f == NULL && fd >= 0)
            close(fd);
        return false;
    }
    ap_log("new API token in %s", path);
    return true;
}

/* ---- the radio loop ---- */

/* --radio when none was given: simulated tags to try it out, but no radio of its own beside
 * network radios, where simulated tags would only mix in with the real ones (#452) */
static void default_radio(opts_t *o)
{
    if (o->radio[0])
        return;
    snprintf(o->radio, sizeof(o->radio), "%s", o->netradio[0] ? "none" : "sim");
    if (!o->netradio[0])
        ap_log("no --radio given: simulated tags (--radio sim); give --radio for a real radio");
}

static const char *msg_name(uint8_t t)
{
    switch (t) {
    case ESL_MSG_POLL: return "POLL";
    case ESL_MSG_IDLE: return "IDLE";
    case ESL_MSG_CONFIG: return "CONFIG";
    case ESL_MSG_FW: return "FW";
    case ESL_MSG_FW_REQ: return "FW_REQ";
    case ESL_MSG_IMG: return "IMG";
    case ESL_MSG_IMG_REQ: return "IMG_REQ";
    default: return "?";
    }
}

static void log_frame(const esl_link_rx_t *f, const esl_radio_event_t *ev, size_t n)
{
    char m[17];
    esl_mac_format(ev->mac, m);
    if (ev->msg_type == ESL_MSG_POLL)
        ap_log("%s poll id=%08lX fw=%u bat=%u model=%u rssi=%d -> %s in %lld us", m, (unsigned long)ev->poll.content_id,
               ev->poll.fw_ver, ev->poll.battery_mv, ev->poll.model, f->rssi, n ? msg_name(ev->reply_type) : "nothing",
               (long long)ap.link.stats.last_us);
    else
        ap_debug("%s %s -> %s", m, msg_name(ev->msg_type), n ? msg_name(ev->reply_type) : "nothing");
}

/* The system clock is taken as right (NTP on the host) once it is past 2024; before that
 * the scheduled content waits for PUT /api/time, as on a C6 without NTP. */
static void sync_clock(void)
{
    time_t now = time(NULL);
    if (now >= 1704067200)
        esl_sched_set_time(&ap.sched, (uint32_t)now, ap_now_ms(), ESL_TIME_NTP);
}

/* The host's time zone (TZ, /etc/localtime) for night mode and the update window (#415), and
   today's date for the date fields in layouts, as ap/main/sched.c on the C6 */
static void local_clock(void)
{
    time_t now = time(NULL);
    struct tm l;
    if (!localtime_r(&now, &l))
        return;
    esl_clock_set_utc_offset((int32_t)l.tm_gmtoff);
    uint32_t t = esl_sched_now(&ap.sched, ap_now_ms(), NULL);
    esl_clock_set_today(t ? (int32_t)(((int64_t)t + l.tm_gmtoff) / 86400) : -1);
}

void ap_request_restart(void)
{
    restart = 1;
    stop = 1;
}

static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

/* Slow disk work away from the radio loop, which must answer a tag within its listening
 * window: the AP id's days and the clock every minute, what was last heard from each tag
 * every hour (as seen_task on the C6) */
static void *housekeeping(void *arg)
{
    (void)arg;
    uint64_t last_seen = ap_now_ms();
    while (!stop) {
        for (int i = 0; i < 60 && !stop; i++)
            sleep(1);
        sync_clock();
        store_files_tick();
        if (ap_now_ms() - last_seen >= 3600000) {
            last_seen = ap_now_ms();
            unsigned n = esl_store_save_seen(&ap.store);
            store_files_sync();
            ap_debug("saved %u tags' last poll", n);
        }
    }
    return NULL;
}

/* SoluM tags on their original firmware (--solum-stock-pan, esl_solum_stock.c), as
 * ap/main/radio.c does on the C6: their frames go to esl_solum_stock_handle first */
#define ESL_SOLUM_STOCK_CHANNEL 20 /* where they look for their gateway */
static esl_solum_stock_t solum_stock;
static uint16_t solum_stock_pan; /* 0: off */
/* the radio they are heard on: the AP's own, or one of their own (--solum-stock-radio) */
static esl_link_t *stock_link = &ap.link;
static esl_link_t stock_own_link;
static volatile sig_atomic_t stock_radio_failed;

/* esl_api_t.solum_stock_off: the radio's firmware has no second PAN (a C6 from before 1.0.1) */
static bool solum_stock_off(void)
{
    return stock_link->no_pan2;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* 16 hex digits in the order the AP shows a MAC (00:11:22:FF:FE:33:44:55) to on-air order */
static bool parse_gw(const char *s, uint8_t gw[8])
{
    uint8_t in[8];
    int n = 0;
    while (*s && n < 8) {
        int hi = hexval(*s++);
        if (hi < 0)
            continue; /* a separator */
        int lo = *s ? hexval(*s++) : -1;
        if (lo < 0)
            return false;
        in[n++] = (uint8_t)(hi << 4 | lo);
    }
    if (n != 8)
        return false;
    for (int i = 0; i < 8; i++)
        gw[i] = in[7 - i];
    return true;
}

/* --solum-stock-gw, or the address kept in DIR/solum-stock-gw, made at the first start: a tag
 * that is not attached yet learns it from the scan reply, and keeps answering only to it */
static bool solum_stock_gw(const opts_t *o, uint8_t gw[8])
{
    char path[300], line[64];
    if (o->solum_stock_gw[0])
        return parse_gw(o->solum_stock_gw, gw);
    snprintf(path, sizeof(path), "%s/solum-stock-gw", o->data);
    FILE *f = fopen(path, "r");
    if (f) {
        bool ok = fgets(line, sizeof(line), f) && parse_gw(line, gw);
        fclose(f);
        return ok;
    }
    uint8_t in[8] = {0};
    f = fopen("/dev/urandom", "rb");
    if (!f || fread(in, sizeof(in), 1, f) != 1) {
        if (f)
            fclose(f);
        return false;
    }
    fclose(f);
    in[0] = (uint8_t)((in[0] & 0xFC) | 0x02); /* a locally administered, unicast EUI-64 */
    f = fopen(path, "w");
    if (!f)
        return false;
    fprintf(f, "%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X\n", in[0], in[1], in[2], in[3], in[4], in[5], in[6], in[7]);
    fclose(f);
    for (int i = 0; i < 8; i++)
        gw[i] = in[7 - i];
    return true;
}

typedef struct {
    esl_link_t *link;
    const esl_link_rx_t *req;
} solum_stock_send_t;

/* One frame of a burst, timed from now (ESL_LINK_REF_NOW) and not from the frame that started
 * it; a stock tag does not acknowledge every fragment, so a refused one does not stop the burst */
static bool solum_stock_send(void *ctx, const uint8_t *psdu, size_t len)
{
    solum_stock_send_t *s = ctx;
    uint8_t tx[ESL_PSDU_MAX];
    if (len + ESL_FCS_LEN > ESL_PSDU_MAX)
        return false;
    memcpy(tx, psdu, len);
    memset(tx + len, 0, ESL_FCS_LEN);
    esl_link_rx_t req = *s->req;
    req.rx_us = ap_clock_us();
    req.ref = ESL_LINK_REF_NOW;
    if (s->link->send(s->link, tx, len + ESL_FCS_LEN, &req) != 0)
        solum_stock.dropped++;
    return true;
}

/* A SoluM stock frame heard on stock_link: answered (or a STATUS logged) and true, or false
 * for esl_link_handle */
static bool solum_stock_frame(const esl_link_rx_t *f, uint64_t now)
{
    esl_link_t *l = stock_link;
    if (!solum_stock_pan || f->len <= ESL_FCS_LEN)
        return false;
    esl_solum_stock_frame_t sf;
    if (!esl_solum_stock_parse(f->psdu, f->len - ESL_FCS_LEN, &sf))
        return false;
    if (sf.msg == ESL_SOLUM_STOCK_MSG_STATUS) {
        l->stats.rx++;
        bool shown = esl_solum_stock_status(&solum_stock, &ap.store, &sf);
        ap_log("solum-stock: status job %08lX msg %02X code %02X%s", (unsigned long)sf.job, sf.status_msg, sf.code,
               shown ? " (shown)" : "");
        return true;
    }
    solum_stock_send_t s = {l, f};
    unsigned n = esl_solum_stock_handle(&solum_stock, &ap.store, &ap.layouts, solum_stock_pan, f->psdu,
                                        f->len - ESL_FCS_LEN, f->rssi, now, solum_stock_send, &s);
    if (!n)
        return false;
    l->stats.rx++;
    l->stats.replies += n;
    ap_debug("solum-stock: answered with %u frame(s)", n);
    return true;
}

/* --solum-stock-radio: their own radio, in a thread of its own; frames of other tags on it
 * (none should be there, on its channel and PAN) are left alone */
static void *stock_radio_loop(void *arg)
{
    const radio_backend_t *b = arg;
    while (!stop) {
        esl_link_rx_t f;
        int r = b->recv(&stock_own_link, &f, 200);
        if (r < 0) {
            ap_log("solum-stock: the radio %s failed", stock_own_link.name);
            stock_radio_failed = 1;
            stop = 1;
            break;
        }
        if (r > 0 && !solum_stock_frame(&f, ap_now_ms()))
            ap_debug("solum-stock: a frame on their radio that is not theirs, left alone");
    }
    return NULL;
}

static const radio_backend_t *find_backend(const char *spec, const char **arg)
{
    const char *colon = strchr(spec, ':');
    size_t sl = colon ? (size_t)(colon - spec) : strlen(spec);
    *arg = colon ? colon + 1 : "";
    for (const radio_backend_t *const *p = backends; *p; p++)
        if (strlen((*p)->scheme) == sl && !strncmp((*p)->scheme, spec, sl))
            return *p;
    return NULL;
}

/* Makes link (opened with backend b, started on its PAN link_pan) hear frames to the gateway's
 * long address on the stock PAN: as a second PAN (a C6 on USB: on the same PAN too, as the C6
 * keeps its own long address on the first), as its own address, or a modem that takes every
 * frame to its PAN (spi-modem) on that PAN. 0, or -1 when it cannot. */
static int stock_listen(esl_link_t *link, const radio_backend_t *b, uint16_t link_pan, const uint8_t gw[8])
{
    bool modem = b == &radio_spimodem || b == &radio_sim;
    if (b == &radio_none)
        return -1; /* network radios answer from their own cache: no stock tags there */
    if (solum_stock_pan == link_pan && link->set_extended_addr)
        return link->set_extended_addr(link, gw);
    if (link->add_pan)
        return link->add_pan(link, solum_stock_pan, gw);
    if (solum_stock_pan == link_pan && modem)
        return 0;
    return -1;
}

static int radio_loop(const radio_backend_t *b)
{
    uint8_t tx[ESL_PSDU_MAX];
    uint64_t last_tick = 0;
    while (!stop) {
        esl_link_rx_t f;
        int r = b->recv(&ap.link, &f, 200);
        if (r < 0)
            return 1;
        uint64_t now = ap_now_ms();
        if (r > 0) {
            esl_radio_event_t ev;
            memset(&ev, 0, sizeof(ev));
            netradio_heard(f.psdu, f.len, now);
            if (stock_link == &ap.link && solum_stock_frame(&f, now))
                continue;
            size_t n = esl_link_handle(&ap.link, &ap.store, &ap.layouts, ap.pan, &f, now, tx, &ev, ap_clock_us, NULL);
            if (ev.msg_type)
                log_frame(&f, &ev, n);
        }
        if (now - last_tick >= 1000) {
            last_tick = now;
            if (now >= (uint64_t)ota_confirm_delay_s() * 1000)
                ota_confirm();
            local_clock();
            esl_sched_tick(&ap.sched, &ap.store, now);
            uint8_t ch = esl_store_channel_step(&ap.store, now);
            if (ch) {
                int err = ap.link.set_channel ? ap.link.set_channel(&ap.link, ch) : -1;
                ap_log("moved to channel %u: %s", ch, err ? "failed" : "ok");
                if (!err && solum_stock_pan && stock_link == &ap.link) {
                    solum_stock.channel = ch; /* the stream head names the channel */
                    if (ch != ESL_SOLUM_STOCK_CHANNEL)
                        ap_log("solum-stock: SoluM tags on their original firmware look on channel %u, not %u",
                               ESL_SOLUM_STOCK_CHANNEL, ch);
                }
            }
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    static opts_t o = {.data = "/var/lib/openesl",
                       .listen = ":80",
                       .channel = ESL_DEFAULT_CHANNEL,
                       .pan = ESL_DEFAULT_PAN_ID,
                       .max_tags = AP_MAX_TAGS,
                       .solum_stock_channel = ESL_SOLUM_STOCK_CHANNEL,
                       .ble_auto_add = 1};
    int rc = parse_args(&o, argc, argv);
    if (rc)
        return rc;
    start_us = ap_clock_us();
    setvbuf(stderr, NULL, _IOLBF, 0);
    default_radio(&o);

    /* the radio backend */
    const char *arg;
    const radio_backend_t *b = find_backend(o.radio, &arg);
    if (!b) {
        fprintf(stderr, "openesl-ap: no radio \"%s\"\n", o.radio);
        usage(stderr);
        return 2;
    }
    const char *sarg = "";
    const radio_backend_t *sb = NULL; /* --solum-stock-radio */
    if (o.solum_stock_radio[0]) {
        sb = find_backend(o.solum_stock_radio, &sarg);
        const char *why = !o.solum_stock_pan ? "needs --solum-stock-pan"
                          : !sb              ? "no such radio"
                          : sb == &radio_none ? "has to be a radio"
                          : sb == b          ? "has to be another kind than --radio (one of each kind per program)"
                                             : NULL;
        if (why) {
            fprintf(stderr, "openesl-ap: --solum-stock-radio %s: %s\n", o.solum_stock_radio, why);
            return 2;
        }
    }
    bool own = b != &radio_none;
    if (!own && !o.netradio[0] && !sb) {
        fprintf(stderr, "openesl-ap: --radio none needs --netradio: without a radio of its own, network radios "
                        "are the only way to the tags\n");
        return 2;
    }

    if (mkdir(o.data, 0700) != 0 && errno != EEXIST) {
        fprintf(stderr, "openesl-ap: cannot create %s: %s\n", o.data, strerror(errno));
        return 1;
    }
    if (!load_token(&o) || !store_files_open(o.data, o.max_tags, (uint16_t)o.next_poll_s, (uint8_t)o.channel))
        return 1;
    ota_init();
    sync_clock();
    ap.pan = (uint16_t)o.pan;

    memset(&ap.link, 0, sizeof(ap.link));
    if (b->open(&ap.link, arg) != 0)
        return 1;
    esl_channel_state_t cs;
    esl_store_channel_state(&ap.store, 0, &cs);
    if (ap.link.start(&ap.link, cs.channel, ap.pan, ESL_AP_SHORT_ADDR, false) != 0) {
        fprintf(stderr, "openesl-ap: the radio did not start\n");
        return 1;
    }

    if (o.solum_stock_pan) {
        uint8_t gw[8];
        void *mem = malloc(esl_solum_stock_mem_size());
        if (!mem || !solum_stock_gw(&o, gw)) {
            fprintf(stderr, "openesl-ap: --solum-stock-pan: %s\n", mem ? "bad or unwritable gateway address" : "no memory");
            return 1;
        }
        solum_stock_pan = (uint16_t)o.solum_stock_pan;
        uint8_t stock_ch = cs.channel;
        uint16_t link_pan = ap.pan;
        if (sb) {
            /* a radio of their own, on their channel and PAN: the openESL tags stay where they are */
            stock_ch = (uint8_t)o.solum_stock_channel;
            link_pan = solum_stock_pan;
            memset(&stock_own_link, 0, sizeof(stock_own_link));
            if (sb->open(&stock_own_link, sarg) != 0)
                return 1;
            if (stock_own_link.start(&stock_own_link, stock_ch, link_pan, ESL_AP_SHORT_ADDR, false) != 0) {
                fprintf(stderr, "openesl-ap: --solum-stock-radio: the radio did not start\n");
                return 1;
            }
            stock_link = &stock_own_link;
        }
        esl_solum_stock_init(&solum_stock, mem, gw, stock_ch);
        /* The tags address their frames to the gateway's long address after the scan, so the
           radio has to answer to it */
        if (stock_listen(stock_link, sb ? sb : b, link_pan, gw) != 0) {
            bool modem = (sb ? sb : b) == &radio_spimodem;
            fprintf(stderr, "openesl-ap: --solum-stock-pan %04X: the radio %s cannot hear those tags%s\n", solum_stock_pan,
                    sb || own ? stock_link->name : "none",
                    !sb && !own ? " (network radios do not serve them; give them a C6 on USB, --solum-stock-radio "
                                  "uart:...)"
                    : modem && !sb ? "; set --pan to it, or give them a C6 on USB (--solum-stock-radio uart:...)"
                                   : "; use a C6 on USB (uart:...)");
            return 2;
        }
        if (!sb && stock_ch != ESL_SOLUM_STOCK_CHANNEL)
            ap_log("solum-stock: the radio is on channel %u, but SoluM tags on their original firmware look on %u: "
                   "move the AP there (Settings page), or give them a radio of their own (--solum-stock-radio)",
                   stock_ch, ESL_SOLUM_STOCK_CHANNEL);
        ap_log("solum-stock: on, PAN 0x%04X, channel %u%s, gateway %02X%02X%02X%02X%02X%02X%02X%02X", solum_stock_pan,
               stock_ch, sb ? " on a radio of their own" : "", gw[7], gw[6], gw[5], gw[4], gw[3], gw[2], gw[1], gw[0]);
    }

    /* the API: as app_main, without WiFi or data sources */
    uint8_t rnd[4] = {0};
    FILE *r = fopen("/dev/urandom", "rb");
    if (r) {
        if (fread(rnd, sizeof(rnd), 1, r) != 1)
            memset(rnd, 0, sizeof(rnd));
        fclose(r);
    }
    ap.changes.boot = (uint32_t)rnd[0] | rnd[1] << 8 | rnd[2] << 16 | (uint32_t)rnd[3] << 24 | 1;
    ap.api.store = &ap.store;
    ap.api.token = o.token;
    ap.api.fw_version = OPENESL_VERSION;
    static char protocols[64];
    snprintf(protocols, sizeof(protocols), "openesl%s%s", solum_stock_pan ? ",solum-stock" : "",
             o.ble[0] ? ",gicisky" : "");
    ap.api.protocols = protocols;
    if (solum_stock_pan)
        ap.api.solum_stock_off = solum_stock_off;
    ap.api.layouts = &ap.layouts;
    ap.api.reset_reason = "poweron";
    ap.api.sched = &ap.sched;
    ap.api.lock = &ap.api_lock;
    ap.api.tagfw = &ap.tagfw;
    ap.api.radio_stats = own ? &ap.link.stats : NULL; /* "replies": the own radio's */
    ap.api.channel_settable = ap.link.set_channel != NULL;
    ap.api.changes = &ap.changes;
    esl_jobs_init(&ap.jobs, ap.changes.boot, ESL_JOBS_MAX * ESL_JOB_TAGS_MAX);
    ap.api.jobs = &ap.jobs;
    ap.api.apid = store_files_apid();
    if (o.netradio[0] && !netradio_start(o.netradio, own))
        return 1;
    if (o.ble[0] && !ble_start(o.ble, o.data, o.ble_tag, o.ble_auto_add, 5000, store_files_images(), &stop))
        return 1;
    if (o.ble[0])
        ap.api.led = ble_led_request;
    if (!http_start(o.listen))
        return 1;

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    if (own)
        ap_log("openesl-ap %s: %s radio on channel %u, PAN 0x%04X", OPENESL_VERSION, ap.link.name, cs.channel, ap.pan);
    else
        ap_log("openesl-ap %s: no radio of its own, network radios only; channel %u, PAN 0x%04X", OPENESL_VERSION,
               cs.channel, ap.pan);
    pthread_t hk;
    bool hk_ok = pthread_create(&hk, NULL, housekeeping, NULL) == 0;
    pthread_t sk;
    bool sk_ok = sb && pthread_create(&sk, NULL, stock_radio_loop, (void *)sb) == 0;
    if (sb && !sk_ok) {
        fprintf(stderr, "openesl-ap: --solum-stock-radio: no thread\n");
        stop = 1;
    }
    rc = radio_loop(b);
    stop = 1;
    if (hk_ok)
        pthread_join(hk, NULL);
    if (sk_ok)
        pthread_join(sk, NULL);
    if (sb && sb->close)
        sb->close(&stock_own_link);
    if (stock_radio_failed || (sb && !sk_ok))
        rc = 1;
    if (o.ble[0])
        ble_stop();
    esl_store_save_seen(&ap.store);
    store_files_sync();
    if (b->close)
        b->close(&ap.link);
    ap_log("stopped");
    return restart ? EXIT_RESTART : rc;
}
