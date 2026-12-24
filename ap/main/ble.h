#pragma once
#include "esp_err.h"
#include "esl_image.h"
#include "esl_layout.h"
#include "esl_store.h"
#include "esl_push.h"

/* The BLE central and the push task for Bluetooth tags with the maker's firmware
 * (docs/ble-tags.md, docs/gicisky-296-bwry.md). Needs CONFIG_ESL_BLE.
 *
 * st, ls and im are the AP's store, layout files and image buffers. The task scans for
 * Gicisky tags (model 0x2E), adds them (CONFIG_ESL_BLE_AUTO_ADD) or the one in
 * CONFIG_ESL_BLE_TAG_MAC, reports them to esl_push_seen, and every
 * CONFIG_ESL_BLE_ROUND_MS sends the image of a tag whose content changed through
 * esl_ble_send. */
esp_err_t ble_start(esl_store_t *st, esl_layouts_t *ls, esl_image_t *im);

/* esl_api_t.led (POST /api/tags/{mac}/led, #495): queues the request for the push task,
 * which sends it before the next image. Any task may call it. ESL_API_LED_NO_LED for a
 * model without an LED, ESL_API_LED_BUSY while the queue is full or BLE has not started. */
int ble_led_request(uint64_t mac, uint8_t model, const esl_push_led_t *led);
