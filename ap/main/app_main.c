#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "ble.h"
#include "radio.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "app";

static esl_store_t store;
static esl_api_t api;

/* Jobs (#421): a job per PUT /api/tags batch, in RAM. The API and the webhook's task
   (health.c) both read them, so they have their own lock. Tags in all kept jobs: 16
   bytes each, so a board without PSRAM keeps fewer (3.2 KB at most). */
#if CONFIG_SPIRAM
#define JOBS_TAGS (ESL_JOBS_MAX * ESL_JOB_TAGS_MAX)
#else
#define JOBS_TAGS 200
#endif
static esl_jobs_t jobs;
static SemaphoreHandle_t jobs_mutex;

static void jobs_lock(void *ctx)
{
    (void)ctx;
    xSemaphoreTake(jobs_mutex, portMAX_DELAY);
}

static void jobs_unlock(void *ctx)
{
    (void)ctx;
    xSemaphoreGive(jobs_mutex);
}
#if CONFIG_ESL_BLE
/* The image buffers' lock (esl_image_ops_t): the radio task and the BLE push task both draw */
static SemaphoreHandle_t image_mutex;

static void image_lock(void *ctx)
{
    (void)ctx;
    xSemaphoreTake(image_mutex, portMAX_DELAY);
}

static void image_unlock(void *ctx)
{
    (void)ctx;
    xSemaphoreGive(image_mutex);
}
#endif

static char ssid[33], password[65], token[129], hostname[33];

static const char *reset_reason_name(esp_reset_reason_t r)
{
    switch (r) {
    case ESP_RST_POWERON:    return "poweron";
    case ESP_RST_EXT:        return "ext";
    case ESP_RST_SW:         return "sw";
    case ESP_RST_PANIC:      return "panic";
    case ESP_RST_INT_WDT:    return "int_wdt";
    case ESP_RST_TASK_WDT:   return "task_wdt";
    case ESP_RST_WDT:        return "wdt";
    case ESP_RST_DEEPSLEEP:  return "deepsleep";
    case ESP_RST_BROWNOUT:   return "brownout";
    case ESP_RST_USB:        return "usb";
    case ESP_RST_JTAG:       return "jtag";
    case ESP_RST_PWR_GLITCH: return "pwr_glitch";
    case ESP_RST_CPU_LOCKUP: return "cpu_lockup";
    default:                 return "unknown";
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition reformatted, stored tag content is lost");
        ESL_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESL_CHECK(err);

    const char *version = esp_app_get_description()->version;
    ESP_LOGI(TAG, "OpenESL AP %s, PAN 0x%04X, max %d tags", version, CONFIG_ESL_PAN_ID, CONFIG_ESL_MAX_TAGS);
    const char *why = reset_reason_name(esp_reset_reason());
    if (!strcmp(why, "poweron") || !strcmp(why, "sw") || !strcmp(why, "usb") || !strcmp(why, "ext"))
        ESP_LOGI(TAG, "reset reason: %s", why);
    else
        ESP_LOGW(TAG, "reset reason: %s", why);

    ESL_CHECK(store_nvs_init(&store, CONFIG_ESL_MAX_TAGS, CONFIG_ESL_NEXT_POLL_S));

#if CONFIG_ESL_RADIO_SNIFFER
    /* Sniffer only: no WiFi, so nothing competes with the radio. */
    ESL_CHECK(radio_start(&store, NULL, CONFIG_ESL_CHANNEL, CONFIG_ESL_PAN_ID));
    return;
#endif

    cfg_get_str("ssid", CONFIG_ESL_WIFI_SSID, ssid, sizeof(ssid));
    cfg_get_str("pass", CONFIG_ESL_WIFI_PASSWORD, password, sizeof(password));
    cfg_get_str("token", CONFIG_ESL_API_TOKEN, token, sizeof(token));
    cfg_get_str("hostname", "", hostname, sizeof(hostname));
    if (!hostname[0]) {
        /* A new AP gets the suffix of its setup network, so two APs on one network don't share
           a name; one that already has a network keeps the old name its users know. Saved, so
           the name stays when the network is set later. */
        uint8_t mac[6];
        if (!ssid[0] && esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP) == ESP_OK)
            snprintf(hostname, sizeof(hostname), "%.27s-%02x%02x", CONFIG_ESL_MDNS_HOSTNAME, mac[4], mac[5]);
        else
            snprintf(hostname, sizeof(hostname), "%s", CONFIG_ESL_MDNS_HOSTNAME);
        cfg_set_str("hostname", hostname);
    }
    if (!token[0])
        ESP_LOGE(TAG, "No API token set (setup page, menuconfig or NVS cfg/token): every HTTP API request gets 401");

    api.wifi = wifi_start(ssid, password, hostname, token, sizeof(token));

#if CONFIG_ESL_MAX_SCHEDULED
    api.sched = sched_start(&store, CONFIG_ESL_MAX_SCHEDULED);
    api.clock = sched_clock();
    store_nvs_set_clock(api.sched);
#endif
    api.store = &store;
    api.apid = store_nvs_apid();
    /* GET /api/tags?since= (#270): a since from before this restart gets the whole list */
    static esl_api_changes_t changes;
    changes.boot = esp_random();
    api.changes = &changes;
    static StaticSemaphore_t jobs_mutex_buf;
    jobs_mutex = xSemaphoreCreateMutexStatic(&jobs_mutex_buf);
    esl_jobs_init(&jobs, esp_random(), JOBS_TAGS); /* a job number from before a restart is not a new one's */
    jobs.lock = jobs_lock;
    jobs.unlock = jobs_unlock;
    api.jobs = &jobs;
    api.token = token;
    static esl_api_lock_t lock;
    api.lock = &lock;
    api.fw_version = version;
    api.reset_reason = why;
#if CONFIG_ESL_RADIO_DRIVER_NET
    api.link = radio_net_link();
    api.links = radio_net_links(&api.n_links);
    api.radio_ops = radio_net_ops();
#elif !CONFIG_ESL_RADIO_STUB
    api.radio_stats = &radio_link.stats;
#if CONFIG_ESL_RADIO_DRIVER_UART
    api.link = radio_uart_link();
#endif
#endif
#ifdef CONFIG_ESL_SOLUM_STOCK_TAGS
    api.solum_stock_off = radio_solum_stock_off;
#endif
#if !CONFIG_ESL_RADIO_STUB && !CONFIG_ESL_RADIO_SNIFFER
    api.tx_power = radio_tx_power();
    api.channel_settable = true; /* radio.c and radio_net.c move it (esl_store_channel_step) */
#endif
    /* A pointer per model; each stored file takes its JSON and its compiled size from the heap. */
    api.layouts = calloc(1, sizeof(esl_layouts_t));
    if (!api.layouts)
        ESL_CHECK(ESP_ERR_NO_MEM);
    ESL_CHECK(layouts_nvs_init(api.layouts));
    /* Content that does not fit the stored files is held back, as after an upload (#186) */
    for (uint8_t m = 1; m < ESL_MODEL_COUNT; m++) {
        unsigned bad = esl_store_check_layout(&store, api.layouts, m, NULL, NULL);
        if (bad)
            ESP_LOGW(TAG, "%u tags of model %s have content that does not fit its layout file", bad, esl_model_name(m));
    }
#if CONFIG_ESL_DATASOURCES
    api.sources = datasrc_start(&store, api.layouts, api.sched);
#endif
    api.tagfw = tagfw_start();
    esl_radio_set_tagfw(api.tagfw);
    /* Images for tags that show what the AP draws: two buffers of the largest screen
       (about 10 KB), drawn when a tag needs one and dropped again (esl_image.h). Without
       Bluetooth only the radio task uses them, so no lock; with it the BLE push task draws
       and records images too (esl_image_draw into its own buffer, esl_store_image_known),
       so they get one. Without the memory the AP still works, but those tags get
       no new content. */
    static esl_image_t images;
    uint8_t *image_mem = malloc(esl_image_mem_size());
    if (image_mem) {
#if CONFIG_ESL_BLE
        static const esl_image_ops_t image_ops = {.lock = image_lock, .unlock = image_unlock};
        image_mutex = xSemaphoreCreateMutex();
        esl_image_init(&images, image_mem, image_mutex ? &image_ops : NULL);
        if (!image_mutex)
            ESP_LOGE(TAG, "no memory for the image lock");
#else
        esl_image_init(&images, image_mem, NULL);
#endif
        esl_radio_set_image(&images);
        /* Drawn after the reply, not in the tag's 20 ms listening window (requirement A3 in docs/requirements.md) */
        esl_radio_set_draw_later(true);
    } else {
        ESP_LOGE(TAG, "no memory for the image buffers (%u bytes)", (unsigned)esl_image_mem_size());
    }
    api_handle_init();
#if CONFIG_ESL_RADIO_DRIVER_IEEE802154
    api.remote = remote_start(true); /* a SoluM remote as a button (docs/solum-remote.md) */
#endif
#if CONFIG_ESL_WEBHOOK
    api.notify = health_start(&api);
#endif
#if CONFIG_ESL_BLE
    api.led = ble_led_request; /* POST /api/tags/{mac}/led: busy until ble_start below has run */
#endif
    ESL_CHECK(http_api_start(&api));
#if CONFIG_ESL_SERIAL_API
    ESL_CHECK(serial_api_start(&api));
#endif

#if CONFIG_ESL_DISPLAY || CONFIG_ESL_RADIO_DRIVER_UART
    err = display_start(&api);
    if (err != ESP_OK)
        ESP_LOGE(TAG, "display: %s", esp_err_to_name(err)); /* the AP works without it */
#endif

    esl_channel_state_t ch;
    esl_store_channel_state(&store, 0, &ch);
    ESL_CHECK(radio_start(&store, api.layouts, ch.channel, CONFIG_ESL_PAN_ID));
#if CONFIG_ESL_BLE
    /* Bluetooth tags with their maker's firmware (docs/ble-tags.md): the BLE central and
       the push task, on the AP's own BLE radio (CONFIG_ESL_BLE). Next to the 802.15.4
       radio where the board has room for both (the S3 with its C6 radio); in the
       Bluetooth AP build (ble.sdkconfig.defaults) the radio mode is the stub, so BLE is the
       only tag radio. The image lock keeps the two tasks' drawing and image records in order. */
    if (image_mem && image_mutex) {
        esp_err_t ble_err = ble_start(&store, api.layouts, &images);
        if (ble_err != ESP_OK)
            ESP_LOGE(TAG, "BLE: %s", esp_err_to_name(ble_err));
    } else {
        ESP_LOGE(TAG, "BLE: no image buffers or no lock for them, no tag can be sent to");
    }
#endif
    /* The tag table is the one thing that grows with the number of tags (store_nvs.c
       stops it before WiFi and HTTP run short); this shows how much
       room is left for it. */
    ESP_LOGI(TAG, "free heap %lu bytes, tag table %u slots of %u bytes", (unsigned long)esp_get_free_heap_size(),
             esl_store_slots(&store), (unsigned)sizeof(esl_tag_t));
#if CONFIG_ESL_OTA
    /* Everything started. A new image with a WiFi network to join is kept once
       it can be reached (wifi.c, api_handle()), otherwise it is good enough now;
       the bootloader goes back to the previous one if it is not kept. */
    ota_watch_running(ssid[0] != 0);
#endif
}
