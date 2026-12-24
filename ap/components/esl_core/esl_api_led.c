/* POST /api/tags/{mac}/led: flash a Bluetooth tag's status LED (#495, docs/gicisky-296-bwry.md) */
#include "esl_api_int.h"

static const struct {
    const char *name;
    uint8_t bits;
} colours[] = {
    {"red", ESL_PUSH_LED_RED},
    {"green", ESL_PUSH_LED_GREEN},
    {"blue", ESL_PUSH_LED_BLUE},
    {"yellow", ESL_PUSH_LED_RED | ESL_PUSH_LED_GREEN},
    {"cyan", ESL_PUSH_LED_GREEN | ESL_PUSH_LED_BLUE},
    {"magenta", ESL_PUSH_LED_RED | ESL_PUSH_LED_BLUE},
    {"white", ESL_PUSH_LED_WHITE},
};

const char *esl_api_led_colour_name(uint8_t bits)
{
    for (size_t i = 0; i < sizeof(colours) / sizeof(colours[0]); i++)
        if (colours[i].bits == bits)
            return colours[i].name;
    return NULL;
}

/* The request from the body (a JSON object, every key optional): color, interval_ms, duration_s */
static int parse(const char *body, size_t len, esl_push_led_t *led, char *msg, size_t msg_max, esl_sb_t *out)
{
    led->colour = ESL_PUSH_LED_WHITE;
    led->interval_ms = ESL_API_LED_INTERVAL_MS;
    led->duration_s = ESL_API_LED_DURATION_S;
    esl_jtok_t *tok = NULL;
    int status = api_parse_json(body, len, &tok, out);
    if (status) {
        free(tok);
        return -status;
    }
    json_t j = {body, tok};
    static const char *const keys[] = {"color", "interval_ms", "duration_s", NULL};
    for (unsigned p = 0, i = 1; p < tok[0].size; p++, i = tok[i + 1].next) {
        bool known = false;
        for (unsigned k = 0; keys[k]; k++)
            known |= esl_json_str_eq(body, &tok[i], keys[k]);
        if (!known) {
            snprintf(msg, msg_max, "unknown key \"%.*s\" (it takes color, interval_ms and duration_s)",
                     tok[i].end - tok[i].start > 32 ? 32 : tok[i].end - tok[i].start, body + tok[i].start);
            free(tok);
            return 422;
        }
    }
    int c = esl_json_obj_get(body, tok, 0, "color");
    if (c >= 0 && tok[c].type != ESL_JSON_NULL) {
        bool found = false;
        for (size_t i = 0; tok[c].type == ESL_JSON_STRING && !found && i < sizeof(colours) / sizeof(colours[0]); i++)
            if (esl_json_str_eq(body, &tok[c], colours[i].name)) {
                led->colour = colours[i].bits;
                found = true;
            }
        if (!found) {
            free(tok);
            snprintf(msg, msg_max, "color must be red, green, blue, yellow, cyan, magenta or white");
            return 422;
        }
    }
    uint16_t v;
    if (api_parse_uint(&j, 0, "interval_ms", ESL_PUSH_LED_INTERVAL_MIN, ESL_PUSH_LED_INTERVAL_MAX, &v) < 0) {
        free(tok);
        snprintf(msg, msg_max, "interval_ms must be %u to %u", ESL_PUSH_LED_INTERVAL_MIN, ESL_PUSH_LED_INTERVAL_MAX);
        return 422;
    }
    if (v)
        led->interval_ms = v;
    if (api_parse_uint(&j, 0, "duration_s", 1, ESL_PUSH_LED_DURATION_MAX, &v) < 0) {
        free(tok);
        snprintf(msg, msg_max, "duration_s must be 1 to %u", ESL_PUSH_LED_DURATION_MAX);
        return 422;
    }
    if (v)
        led->duration_s = v;
    free(tok);
    return 0;
}

int api_tag_led(const esl_api_t *api, uint64_t mac, const esl_api_req_t *rq, esl_sb_t *out)
{
    if (strcmp(rq->method, "POST") != 0)
        return api_error(out, 405, "method not allowed");
    esl_tag_t t;
    if (!esl_store_get(api->store, mac, &t))
        return api_error(out, 404, "unknown tag");
    char msg[MSG_MAX];
    esl_push_led_t led;
    int status = parse(rq->body, rq->body_len, &led, msg, sizeof(msg), out);
    if (status < 0)
        return -status; /* api_parse_json wrote the error */
    if (status)
        return api_error(out, status, msg);
    if (!api->led)
        return api_error(out, 422, "this AP has no Bluetooth: only a Bluetooth tag's LED can be flashed");
    switch (api->led(mac, t.model, &led)) {
    case ESL_API_LED_QUEUED:
        break;
    case ESL_API_LED_NO_LED:
        return api_error(out, 422, "this tag has no LED the AP can flash (only Bluetooth tags have one)");
    default:
        return api_error(out, 503, "busy: try again");
    }
    char m[17];
    esl_mac_format(mac, m);
    esl_sb_printf(out, "{\"mac\":\"%s\",\"led\":\"queued\",\"color\":\"%s\",\"interval_ms\":%u,\"duration_s\":%u}", m,
                  esl_api_led_colour_name(led.colour), (unsigned)led.interval_ms, (unsigned)led.duration_s);
    return 202;
}
