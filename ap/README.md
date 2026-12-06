# AP firmware (ESP32-C6, ESP-IDF)

The access point: an HTTP API over WiFi for any client software, and an 802.15.4 radio towards the tags. It holds no business logic, only text fields per tag, and draws each tag's screen from them. One ESP32-C6 is the whole AP; other boards, such as an ESP32-S3 with a C6 as its radio, are in [boards/](boards/README.md).

- **Build:** `python build.py` (one or every board, ESP-IDF v5.5.5), or `idf.py build flash monitor` for the default board. See [Build and flash](#build-and-flash).
- **Test:** `make` in `test/`, on the PC with no hardware. See [Tests on the PC](#tests-on-the-pc).
- **Start in the code:** `components/esl_core/` is plain C and holds the logic (API, store, drawing, radio replies); `main/` is the ESP-IDF glue. The [code map](../docs/code-map.md) says where to start for a change.
- **Reference:** the API in [docs/openapi.yaml](../docs/openapi.yaml), the radio protocol and layout format in [docs/protocol.md](../docs/protocol.md).

## Layout

```
ap/
  components/esl_core/    plain C, no ESP-IDF dependency, tested on the PC
    esl_content   content model, serialisation, content_id (CRC32)
    esl_text      UTF-8 -> Latin-1 (æøå, dashes, curly quotes; unknown -> '?')
    esl_proto     POLL/IDLE/CONFIG/IMG/IMG_REQ/FW/FW_REQ and the 802.15.4 frame (15-byte header),
                  MAC and model as text; constants from shared/proto.h
    esl_radio     receive path: frame -> POLL, IMG_REQ or FW_REQ -> store/images -> reply frame;
                  fake tag (with images, firmware and CONFIG) for the stub and tests
    esl_store     table MAC -> content + settings + status, diffing, the answer to a POLL
                  (priority CONFIG, then the image, then firmware)
    esl_layout    layout files per tag model: storage, version, drawing with them
    esl_layout_compile  layout file (JSON) -> the binary the AP draws with, checked per model
    esl_render    draws a tag's content into its image; esl_image sends it
    esl_solum_stock  SoluM's stock-firmware protocol, next to esl_radio: its frames
                  (E0/D7/AA/F4 -> E1/D8/AD/DE) and its image (1-bit BMP behind a page
                  block, zlib); one vendor's, so another is a sibling file
    esl_persist   blob formats for NVS (content and settings per tag)
    esl_sched     scheduled content ("at") and the AP's clock
    esl_source    data sources (/api/sources): configuration, MET's answer -> values -> content
    esl_json      small JSON parser and writer
    esl_health    health flags per tag (silent, unseen, draw_failed, low_battery, content_error) for /api/health, the dashboard and the webhook
    esl_barcode   barcode checks (Code 128, EAN-13) for content the tags must encode
    esl_crc32     CRC32 for content_id and the layout version
    esl_api       HTTP API (routes, token, validation), independent of the HTTP server
    esl_wifi      WiFi setup: checks, the /setup form and page, GET/PUT /api/wifi JSON
    esl_screen    the status screen's lines and their rendering (ESL_DISPLAY)
  main/                   ESP-IDF glue
    app_main.c  startup         store_nvs.c  mutex + NVS storage (tags and layouts)
    sched.c     scheduled content in NVS, its task, NTP
    wifi.c      WiFi, setup network, mDNS     http_api.c   esp_http_server -> esl_api_handle(), /setup, /dashboard
    webui.py    packs web/'s dashboard into the firmware at build time (ESL_WEB_DASHBOARD)
    captive.c   DNS server of the setup network (captive portal)
    radio_ieee802154.c  AP and sniffer modes, calls esl_radio_handle()
    radio_stub.c        simulated tags (esl_faketag), no radio
    serial_api.c        the API over the USB port, "@ESL" frames next to the log
    health.c            posts the health report to the webhook when it changes (ESL_WEBHOOK)
    datasrc.c           fetches the data sources (MET Norway) and sets their tags' content (ESL_DATASOURCES)
    ota.c               new AP firmware through POST /api/ota (ESL_OTA)
    display.c           status on a small ST7789 LCD (ESL_DISPLAY, boards/c6-supermini-lcd)
  boards/                 one folder per AP board: board.json, sdkconfig.defaults, partitions.csv (boards/README.md)
    c6-supermini/       ESP32-C6, 4 MB: NVS of 468 KB, two app slots for OTA, 448 KB for tag firmware (7 tag models; the default)
    c6-supermini-lcd/   the same with the 0.96" status screen
    c5-wroom-1u-n16r8/  ESP32-C5 with 16 MB flash and 8 MB PSRAM, external antenna (experimental)
  build.py                builds one or every board into out/ (merged image and OTA image)
  linux/                  the AP as a Linux program, openesl-ap (docs/linux-ap.md)
  test/                   host unit tests (Makefile)
```

## Build and flash

- **ESP-IDF v5.5.5**, pinned (requirement G5 in [docs/requirements.md](../docs/requirements.md)). `dependencies.lock` pins the managed components for the ESP32-C6. Other chips get `dependencies.lock.<chip>` on their first build, to be committed too; the C5 and S3 ones are not committed yet, so those builds are not pinned.
- **Boards:** each board in `boards/` has its chip, flash size, partition table and options; see [boards/README.md](boards/README.md).
- **Partition table:** the C6 Super Mini's (`boards/c6-supermini/partitions.csv`) needs 4 MB flash (the ESP32-C6FH4 of the Super Mini and the LCD boards): 468 KB NVS and two 1.5 MB app slots `ota_0`/`ota_1` for OTA (the image is about 1 MB).
- **Older tables:** a board flashed with an older table (one app slot, or 84 KB NVS with the app at 0x20000) must have its flash erased first (`idf.py erase-flash`, or the web page's Flash AP tab, which offers it), since the partitions moved. Erasing takes the stored tags, layout files and settings with it: `esl-client backup ap.json` before and `esl-client restore ap.json` after keeps them (`tools/esl-client/README.md`).

```bash
cd ap
idf.py menuconfig                  # the ESP32-C6 Super Mini (boards/c6-supermini), as before
idf.py build flash monitor
python build.py --list             # the boards
python web/build.py --wasm         # the renderer for the Design tab (the S3 and C5 boards; Emscripten)
python build.py c5-wroom-1u-n16r8  # one board: build-<board>/, and out/<artifact>.bin + -ota.bin
idf.py -B build-c5-wroom-1u-n16r8 -p /dev/ttyACM0 flash monitor
```

The chip comes from the board (`-DBOARD=...`, default `c6-supermini`), so `idf.py set-target` is not needed.

`build.py` makes each `build-<board>/` folder's `sdkconfig` again from the defaults whenever a `sdkconfig.defaults` that board reads has changed (and once for a folder made before it kept track); it says so, and keeps the old file as `build-<board>/sdkconfig.before-reset`, so changes made there with menuconfig can be copied back. A plain `idf.py build` in `ap/` (with `ap/sdkconfig`) is not checked: after a change in `sdkconfig.defaults`, delete `ap/sdkconfig` before building, or the image is built with the old settings (for example without `-Os`, about 190 KB bigger on the C6).

A board with `ESL_WEB_DESIGNER` packs the renderer from `web/dist/wasm/` (or the directory in `OPENESL_WASM`); the build stops if it is missing or older than what it is built from (`renderer_inputs()` in `web/build.py`: `web/wasm/web_api.c`, the AP's layout and drawing code, the tag's fonts and headers, the boards' `limits`), also on an incremental `idf.py build`, so run `python web/build.py --wasm` again after changing those.

**Updating an AP in use over USB, and keeping its data.** What the AP stores (tags, layout files, WiFi, token) is in NVS at 0x9000, which ways of flashing treat differently:

| Way | NVS (tags, layouts, WiFi, token) |
|---|---|
| The web page's Flash AP tab, on an AP that runs OpenESL | kept: it writes the bootloader, the partition table, blank `otadata` and the app in `ota_0`, nothing else |
| `esl-client --serial <port> ota openesl-ap-...-ota.bin --wait` (also on Windows with `pip install pyserial`) | kept: the same as an OTA update over WiFi, through the USB port (`POST /api/ota` in parts); the partition table is not changed |
| `esptool --port <port> erase-region 0x7E000 0x2000`, then `esptool --port <port> write-flash 0x90000 openesl-ap-...-v<version>-ota.bin` (also on Windows) | kept: the app goes to `ota_0` and the blank `otadata` makes the AP boot it; the partition table is not changed. Writing 0x90000 alone is not enough: after an OTA update the AP may boot `ota_1` (0x210000 on the C6), and would keep running the old app. The offsets are the same on every board in `boards/` |
| `idf.py flash` | kept, as the web page |
| A release's single `openesl-ap-...-v<version>.bin` (without `-ota`, for any board) written at 0x0 (`esptool write-flash 0x0 ...`) | **erased**: the file is one image from 0x0 to the end of the app, and the gap between the partition table and the app (NVS and `otadata`) is blank bytes |

So the single file is only for a new board or one that is erased anyway. When a release needs a new partition table (as when `tagfw` came), use the web page's Flash AP tab, or take `esl-client backup ap.json` first.

## Tests on the PC

```bash
cd ap/test
make          # build and run (needs cc/gcc/clang)
make SAN=1    # with AddressSanitizer and UBSan (needs libasan/libubsan; on Fedora: dnf install libasan libubsan)
```

Without gcc/clang on Windows: `pip install ziglang`, then build for Linux with `python -m ziglang cc -target x86_64-linux-musl ...` (zig's native Windows target fails in its mingw libc). Run the binary in WSL.

What the tests cover:

- **Core:** CRC32, text conversion, content, messages and frames, the NVS format, JSON, the table (including locking and persistence).
- **Layout files:** the compiler with the example files in `tag/designs/layouts/` and every error message, and storage.
- **The API:** auth, validation, batches, limits, layouts and named content, settings, the token lockout (also for the `/setup` form), OTA routing, the field limit.
- **WiFi setup:** form decoding, the setup page and its escaping, token rules, `/api/wifi`.
- **The status screen:** every WiFi state, the tag line in its three colours, long text cut before the edge, odd sizes.
- **The radio path end to end with fake tags:** new tag, same content (no redraw), new content, a lost first IMG block, AP restart, tag restart, a tag without images, next_poll_s, frames that must be ignored, 24 tags in one batch (G3).
- **Per-tag settings over CONFIG:** the fake tag uses the new interval, confirms with `cfg_ver`, gets them again after a tag restart but not after an AP restart; an old-firmware fake tag never gets CONFIG but still gets its interval. Also the run-time default interval in NVS.
- **Images:** drawn when the tag shows another, sent in blocks in one wake-up, named layouts drawn from the file, a new or deleted file, lost blocks, busy buffers, drawing after the reply with many tags waiting at once and on an IMG_REQ for content changed meanwhile, RLE and the 2D code (with a decoder of its own written from the protocol, in place and not, and edge cases).
- **Scheduled content and the clock** (`test_sched.c`), the health report and the webhook body.
- **SoluM's stock-firmware protocol** (`test_solum_stock.c`, `esl_solum_stock.c`): the model bytes, the frames both ways, the 1-bit BMP and its zlib round-trip (checked with an inflater of its own), and the per-tag state machine.

The test reads `../../tag/designs/layouts/*.json`, so run it from `ap/test`.

The whole AP also runs on the PC as a program, with simulated tags: `make -C ap/linux test` ([docs/linux-ap.md](../docs/linux-ap.md)).

Not covered here: the ESP-IDF glue in `main/` (built in CI and run on hardware), radio timing (must be measured on hardware, requirement A3), WiFi and coexistence, and OTA writing and rollback on real flash.

## How content and diffing work

- `content_id` = CRC32 of layout, flags and text fields (never 0). The same content twice gives `changed:false`, no NVS write and no redraw on the tag. A tag that shows images reports the image id (CRC-32 of the image bytes) in POLL instead; the API shows it as `shown_image_id`, and `shown_content_id` is the content's id while the tag shows that content's image.
- Trailing empty fields are removed before the id is computed, so `["a",""]` and `["a"]` are the same content.
- Content with a layout from a layout file is stored by name; the id covers the name, so it is the same on both models. The AP looks the name up in the file for the tag's model each time it draws the tag's image.
- Text comes in as UTF-8 and is converted to Latin-1, what the fonts have (æøå, `°`; others become `?`). Up to 16 fields share 256 bytes (`ESL_MAX_FIELDS` and `ESL_CONTENT_FIELD_SPACE` in `shared/proto.h`; 6 and 96 up to 0.9.2, what the CONTENT message the tags used to get had room for), one length byte per field plus the text, so the AP rejects more than 255 bytes in one field, 252 with four, or 240 with sixteen, with `422`. `fields` may be a list (by position) or an object by the layout's field names. Empty fields at the end are dropped first and cost nothing. `tag/tools/label_design.py` checks the same limit.
- A tag is `pending` until it reports in a POLL the id of the image the AP drew for its content. After an AP restart the content is read from NVS; a tag that already shows it gets IDLE, not a redraw.
- Every tag the AP has heard stays in the table across a restart or an OTA update, also one that only polls and has no content: what it said last (model, firmware, battery, signal) and the wall-clock time of its last POLL are kept in NVS (`s<slot>` in `esl_tags`, `esl_persist.h`). The record is written when a tag is new or changes model or firmware, every hour for the tags heard since, and right before an OTA restart, so one small write per tag per hour at most. After the restart such a tag shows those values with `seen_s_ago` counted from that time (once the AP knows the time again), and after the usual quiet period it is flagged `unseen` like any tag that has not polled since the restart; a tag that went quiet before the update is not forgotten. Flashing over USB from the web page's Flash AP tab keeps it too. Erasing the flash (the web page's "Erase and flash as new", `idf.py erase-flash`) clears everything; use `esl-client backup` and `restore` for that.
- Unknown tags that send POLL are added to the table without content (`content_id:0`). If the table is full, the tag that was seen longest ago and has no content is replaced when a client sends content for a new MAC.

## How the AP draws a screen

`esl_render.c` draws a tag's screen from its content, for the tag's model, and the tag only shows the image (`esl_image.h`, protocol.md part 1 "Image transfer"). The page's previews (`web/`) and `tag/tools/render_host.py` run the same code, so what they show is what the tag gets.

- A layout is a list of elements: a text element puts one field in a box, a rectangle element fills a box, a barcode element draws a field as Code 128 or EAN-13 (`tag/src/barcode.c`). Rectangles are drawn first, then the barcode, then the text; white text clears pixels, so white text on a black rectangle gives an inverted field.
- **Text that is too long:** Each text element has a list of up to three fonts. The first font in which every character exists and the text fits on the element's lines, without truncation and without breaking a word, is used. If none fits, the last font is used, wrapped, and the last line ends with "…". Lines break at the last space that fits; a lone unit like "g" at the end goes down together with the number before it.
- Layout 1, "price": the name at the top, in the medium font on up to two lines (three on the 1.54"), or in the small font on up to three lines. The price right-aligned in the large font, then the mid font, then the medium font (e.g. "2 for 30", which the price fonts lack); all three sit on the same baseline. If flag bit 0 is set the price is inverted: white digits in a black box, `ESL_INVERT_PAD` pixels around the font cell, right-aligned at the margin. The box must hold the whole font cell, so on the 2.9" a highlighted price uses the mid font; the 1.54" has room for the large one. The subtitle in the small font at the bottom.
- Layout 2, "text": four lines in the medium font, or the small font for a line that does not fit. On the 1.54" each line may use two text lines.
- Flag bit 1 gives a black frame around the whole screen.
- Layouts from a layout file (A12-A14, below) use the same elements.

Choices: **Highlighted price:** `price_highlight` gives white digits in a black box (like SoluM's own tags), not just bold black. On the 2.9" the box only fits the mid font (36 px), so a highlighted price is smaller than a plain one. **Shrinking text:** a long name or text line changes to the small font before it is truncated. This shows more of the text, but tags side by side can end up with different font sizes.

## SoluM stock-firmware tags (a second protocol)

Some SoluM tags in the field still run the vendor's own firmware and never speak the openESL protocol. With `ESL_SOLUM_STOCK_TAGS` (off by default) the AP answers them too: `esl_solum_stock.c` recognises their frames — scan, activate, poll and a status report — and replies with the scan or activate reply, or with a burst of image fragments, next to `esl_radio_handle()` on the same link (a tag that speaks another protocol gets another handler, not another link). It draws the tag's content with the same `esl_render` and sends it in SoluM's own image format: a 1-bit BMP, zlib-compressed (`esl_solum_stock_deflate`, fixed Huffman, written from RFC 1950/1951), behind a small page block. Only the 2.9" (`ESL_MODEL_29`) and 1.54" (`ESL_MODEL_154`) panels are known; the content is stored and diffed per tag exactly as for an openESL tag, keyed by the tag's EUI-64. This is one vendor's protocol, not a general stock-firmware driver: another brand's factory firmware is another handler (`esl_link.h`).

A SoluM stock tag keeps the vendor's PAN (`ESL_SOLUM_STOCK_PAN_ID`, 0x1234), which the radio hears as a second 802.15.4 interface next to the openESL PAN (multi-PAN, `esl_link_t.add_pan`: `CONFIG_IEEE802154_MULTI_PAN_ENABLE` on the C6/C5's own radio, `ESL_COPROC_CFG_PAN2` for a C6 on the cable or on USB), so one AP serves both kinds of tags. Both share one channel, so set the AP to the stock tags' channel (SoluM's network uses channel 20; openESL channel 25). The Linux AP can instead give them a radio of their own on channel 20 (`--solum-stock-radio`, a C6 on USB), so its openESL tags keep their channel. A radio without a second PAN serves the stock tags only with `ESL_PAN_ID` set to their PAN. The boards that can have it carry a `solum-stock` variant (`python build.py --variant solum-stock <board>`); the Linux AP takes `--solum-stock-pan`. Such a tag also addresses its frames to its gateway's long address; the AP presents `ESL_SOLUM_STOCK_GW_ADDR` when set (16 hex digits in the order the AP shows a MAC, as on the gateway's sticker, e.g. `00:11:22:FF:FE:33:44:55`), otherwise its own 802.15.4 address, which a tag that is not attached yet learns during its scan. A SoluM stock tag is listed in `GET /api/tags` like any other: its scan, activate and poll frames go through `esl_store_note_seen()`, which adds it to the table with its model, signal and last-seen (its frames carry no battery reading, so that stays empty), and its content is stored and drawn per tag as usual. A status report is logged (`F4`, with the code that says why a screen did not take); code 0 marks the job's content as shown, so it is no longer `pending`.

## HTTP API

The reference is [docs/openapi.yaml](../docs/openapi.yaml), shown with test requests in the API tab of the web page; [docs/protocol.md](../docs/protocol.md) part 2 has an overview. `make openapi` in `test/` checks the spec against the code.

- **Code:** the API lives in `components/esl_core/esl_api*.c`: `esl_api.c` has the route table, and each resource has its own file (`esl_api_tags.c`, `esl_api_layouts.c`, `esl_api_config.c` ...); to add an endpoint, add a line to the table, the handler in its resource file and the path in `docs/openapi.yaml`.
- **Token:** every call requires `Authorization: Bearer <token>` (an empty token always gives `401`). Five wrong tokens in a row lock the API for 60 s: every request, also with the right token, gets `429` until then, and `POST /api/ota` counts the same way (`esl_api_auth_check()`, `esl_api_lock_t`). The USB port has no token and no lockout.

```bash
curl -X PUT http://openesl.local/api/tags/00000123456789A8 \
  -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"layout":"price","fields":["Milk 1 L","24.90","per litre 24.90"],"price_highlight":true}'

curl -H "Authorization: Bearer $TOKEN" http://openesl.local/api/tags
```

Every tag object also has `"model"`, `"draw_failed"`, `"content_error"` and the image fields (the `Tag` schema in openapi.yaml).

### Layout files (requirements A12-A14)

The file format, the checks and the endpoints are in [docs/protocol.md](../docs/protocol.md) part 3 and part 2; the radio transfer in part 1. In short:

```bash
curl -X PUT http://openesl.local/api/layouts/2.9 -H "Authorization: Bearer $TOKEN" \
  --data-binary @../tag/designs/layouts/2.9.json
curl -X PUT http://openesl.local/api/tags/00000123456789A8 -H "Authorization: Bearer $TOKEN" \
  -d '{"layout":"shelf","fields":["Kaffe 500 g","49,90","kr 99,80/kg","Tilbud"],"price_highlight":true}'
```

- `PUT /api/layouts/{model}` compiles the file for that model (`esl_layout_compile`) and answers `422` with the place and reason if it cannot be drawn (outside the screen, unknown font, box lower than its font, more than 32 text lines or 20 rectangles per layout, more than 2048 bytes compiled, ...). The JSON is stored in NVS (namespace `esl_layouts`) and compiled again at boot.
- The version is the CRC-32 of the compiled binary. The file stays on the AP: a new version draws each tag's screen again, and a tag gets the new image at its next poll.
- The content the model's tags already have is checked against the new file, as `PUT /api/tags` checks new content (`esl_store_check_layout`), again at boot, and for one tag at its next POLL (or before its image is drawn, whichever is first) when its content or model changed since (content from the schedule, or set before the model was known; `esl_store_check_tag`). A tag whose barcode, QR code or number no longer fits its box is listed in the answer (`content_errors`, the first 16, and `content_errors_total`); the file is stored all the same, and that tag's content is held back (`content_error` in `GET /api/tags`) until it gets content that fits or a file it fits.
- Models with the same screen can share one file (#181): a model whose entry in `shared/models.json` has `"same_as": "2.9"` has no file of its own, and its tags are drawn with the 2.9 file (`esl_model_layout_model`; `esl_layout.c` looks every read of a model's file up through it). `PUT` and `DELETE /api/layouts/{model}` give `409` for such a model and name the file to use; `GET /api/layouts` shows `same_as` and `used_by` for each model; a new 2.9 file is checked against the content of the other model's tags too. `tools/gen_models.py` refuses `same_as` between screens of another size or colours, and so does the AP (the model then keeps its own file). The host tests in `test/sameas/` build the core with a registry of their own that has such models.
- A stored file takes its JSON and its compiled size from the heap (plus about 0.7 KB for the names and limits), not `ESL_LBIN_MAX` per model.
- `layout` in `PUT /api/tags` may name a layout in the file (A14). It must be in the file for the tag's model once the model is known, or in either file before that; otherwise `422`.

### Over the USB port

With `ESL_SERIAL_API` (on by default; the console is on the built-in USB-Serial-JTAG port) the same API also answers on the USB port, for setups without WiFi. Requests and replies are framed lines in the log stream:

```
host -> AP:  @ESL <seq> <METHOD> <uri> <len>\n<len bytes body>
AP -> host:  @ESL <seq> <status> <len> <len bytes body>\n
```

A reply that grows with the tag table (`GET /api/tags`) comes in pieces of up to 23 KB: every piece but the last has `+` after its length (`@ESL 7 200 22912+ {"ap":...`), and the host joins them; log lines can come between pieces, never inside one. No token is needed there, since whoever has the cable has the device. WiFi can be set this way too: `esl-client --serial /dev/ttyACM0 wifi "Network" --password ...` (`PUT /api/wifi`). `tools/esl-client --serial /dev/ttyACM0 ...` speaks this. HTTP and serial requests take turns through one mutex (`api_handle()` in http_api.c).

## Tag settings (poll interval and CONFIG)

Each tag can have its own settings, set with `PUT /api/tags/{mac}/config` (`poll_s`, `max_poll_s`, `lost_ap_s`), and the AP has a default interval for tags without their own `poll_s`, set with `PUT /api/config`. Details: [docs/protocol.md](../docs/protocol.md) parts 1 and 2.

- The interval reaches every tag through `next_poll_s` in every reply (IDLE, CONFIG, IMG, FW), so older tag firmware gets it too.
- Tags that send `cfg_ver` in POLL (14 bytes; firmware that downloaded layout files sent 18, and the AP ignores the rest) also get a CONFIG message (type 0x08) whenever their `cfg_ver` differs from the AP's version of their settings. CONFIG goes first; a new image comes on the next poll (protocol.md part 1, "Priority"). `config_pending` in the API shows when a tag has not confirmed.
- `cfg_ver` is a 16-bit hash of the settings (0 = all defaults), so it needs no state of its own and nothing is resent after an AP restart.
- NVS: per-tag settings are blob `c<slot>` in namespace `esl_tags` next to the content blob `t<slot>`; the default interval is `poll_s` (u16) in namespace `cfg`. `PUT /api/config {"poll_s":null}` erases it, and the `menuconfig` value (`ESL_NEXT_POLL_S`) applies again.
- A tag with its own settings counts as holding data: it is not evicted when the table is full, and `DELETE` erases its settings too.

## Scheduled content

`"at"` (Unix seconds, UTC) in `PUT /api/tags` sets content at a given time instead of now: new prices from Monday 07:00, or a sale that starts and one that ends it. The AP applies it itself, so the client does not need to run then (`esl-client sync prices.csv --at "2026-10-19 07:00"`).

- **Time zone:** `PUT /api/config {"tz": "CET-1CEST,M3.5.0,M10.5.0/3"}` (NVS `cfg/tz`, a POSIX TZ string; UTC without it) sets `TZ` for the whole firmware at boot and at once when changed, so `localtime()` gives local time. The clock and `at` stay in UTC.
- **Clock:** the AP has none that survives a restart. It gets the time from NTP once it is on WiFi (`ESL_NTP_SERVER`, default `pool.ntp.org`, or the server set with `PUT /api/config {"ntp": ...}`, NVS `cfg/ntp`), or from `PUT /api/time`; `esl-client` sets it from the computer before it schedules anything if the AP does not know it. Without a known time `at` gives `409`, and after a restart without NTP nothing is applied until the time is set again; then the entries that came due meanwhile are applied, the latest per tag.
- **Room:** `ESL_MAX_SCHEDULED` (menuconfig, default 256, 0 turns it off) entries for all tags together; a tag can have several (the same tag and time replaces). Each costs 16 bytes of RAM and up to about 160 bytes of NVS (blob `s<slot>` in namespace `esl_sched`) while it waits, and is erased once applied.
- **Applying:** a task (`main/sched.c`) checks every second and sets the content as `PUT /api/tags` would have; the tag then gets it at its next poll.
- **Waking the tag:** after each change (and once a minute) the task tells the store when each tag's next entry is due (`esl_store_note_due`). A tag that polls before then gets `next_poll_s` = time left + 2 s instead of its interval, if that is shorter, so the price shows a few seconds after `at` even with a long interval. It needs one poll between scheduling and `at`, so schedule at least one interval ahead. The radio path does not take the schedule's lock (which is held during NVS writes); the due time sits in the tag table.
- **Recurring (#415):** `"repeat": "daily"` or `"weekly"` with `at` keeps the entry after it is applied and moves it on to the same local time the next day or week (`esl_sched_add_repeat`). The local time in the day or week is kept in the blob (6 bytes more, ending in 0xE5), and each next time is worked out with the offset from UTC at that time (`utc_offset_at`, from `TZ`), so it follows daylight saving time. The same tag and time replaces only an entry of the same kind: a one-off entry at a recurring one's time is kept beside it and wins on that time. When several of a tag's entries came due while the AP was off, the one due last wins; a recurring one counts with its last time that passed. Firmware before 0.11.0 ignores such a blob at boot (its length does not match).
- Content sent without `at` leaves scheduled entries in place; `DELETE /api/schedule/{mac}` removes them, and `DELETE /api/tags/{mac}` removes them with the tag. `GET /api/schedule` lists them with their content, `GET /api/tags/{mac}` gives the times under `scheduled`.
## Health and webhook

`GET /api/health` lists the tags that need attention, for monitoring: `silent` (no poll for `silent_s`, default 3 x the interval the AP sends the tag), `unseen` (in the table from NVS, but no poll since the AP started for that long), `draw_failed`, `low_battery` (below `battery_mv`, default 2500; a tag that reports 0 cannot measure it) and `content_error`. `?silent_s=600&battery_mv=2400` changes the thresholds for one call, and `ok` says whether anything is listed. `esl-client health` prints it and exits 1 when there are problems.

With `PUT /api/config {"webhook":"http://host:port/path"}` (`esl-client config --webhook ...`, kept in NVS `cfg/webhook`) the AP posts the same report, with `changed` = how many tags' problems differ from the last report, to that URL whenever it changes.

- `health.c` checks every `ESL_HEALTH_PERIOD_S` (30 s).
- Plain HTTP, no retries: a failed POST is logged and the change goes out with the next one.
- The logic is in `esl_health.c` and `esl_api_health()` (host-tested); the task and `esp_http_client` are the ESP-IDF side (`ESL_WEBHOOK`, on by default).
- Jobs (#421, docs/protocol.md "Jobs"): a `PUT /api/tags` batch with `"notify":true` is posted to the same URL once every tag in it is delivered, failed, replaced or timed out, as `{"event":"job", ...}` (a health report has no `event`). One job per round, five tries. The jobs are in `esl_jobs.c` (RAM only: the last 16, and on a board without PSRAM at most 200 tags between them; a new job pushes out the oldest that has ended and been posted first) behind their own mutex, as both the API and this task read them.

## Data sources

On the S3 boards (`ESL_DATASOURCES`) the AP fetches content for itself: the weather forecast for a place from MET Norway, every 30 minutes or less often, filled into the source's field templates and set on its tags as `PUT /api/tags` would. Details, every value and MET's terms: [docs/data-sources.md](../docs/data-sources.md).

- **API:** `GET`/`PUT /api/sources`, `POST /api/sources/refresh`, and the Dashboard's "Weather and data sources" card.
- **Storage:** the list is kept in NVS `cfg/sources`. The last answer of each source is kept in PSRAM, sent back with `If-Modified-Since`, and used again when only the layout, fields or tags changed. The AP never asks MET before an answer's `Expires`.
- **Code:** the configuration, the API, MET's JSON and the content are in `esl_source.c` (host-tested, `test_source.c`); `datasrc.c` is the task with `esp_http_client`.

## OTA: new AP firmware (requirement A10)

`POST /api/ota` with the app image as the body writes it to the app slot that is not running (`ota.c`, `esp_ota_*`).

- **Which file:** `esl-client ota build/esl_ap.bin`, or `openesl-ap-esp32c6-<version>-ota.bin` from a release (`openesl-ap-esp32c6-lcd-<version>-ota.bin` on a board with the LCD). Not the merged `openesl-ap...bin`, which has the bootloader in front.
- **What stays:** the last byte makes that slot the boot slot and the AP restarts a second after the reply. Tag content, settings, every tag's last poll (saved just before the restart) and layout files stay, since they are in NVS.
- **WiFi or USB:** over WiFi the whole image goes in one request. Over the USB port it goes in parts (`?offset=N&total=T`; `esl-client` sends 16 KB at a time), since the serial driver drops bytes when its buffer is full.
- **Rollback:** with `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` the new image must confirm itself. Once everything in `app_main` has started, it is kept as soon as WiFi has an address or the API has answered a request over WiFi or USB (`ota_watch_running()`, `ota_confirm_running()`). If it never gets there within three minutes (it broke WiFi, say), the AP restarts into the old slot, so an update over WiFi cannot leave the AP reachable only over USB. If it crashes before, the next reset boots the old slot. Without a WiFi network to join it is kept once it has started.
- **`GET /api/ota`** shows which slot runs and what the other holds, whether the running image is kept yet (`confirmed`) and whether it has the status screen (`display`), which the dashboard uses to offer the right release image.
- Flashing over USB (`idf.py flash`, the web flasher) still works and always writes `ota_0`. `ESL_OTA` (on by default) turns the endpoint off, and a one-slot partition table answers `501`.

### Tag firmware

`PUT /api/tag-firmware` (`esl-client tag-ota openesl-tag-<model>-<version>-ota.bin`) stores firmware for one tag model in the `tagfw` partition (64 KB per model, `tagfw.c`, `esl_tagfw.c`). The AP sends it to the tags of that model over the radio, block by block, when they have nothing else waiting ([docs/tag-ota.md](../docs/tag-ota.md), [docs/protocol.md](../docs/protocol.md) "Firmware transfer").

- `GET /api/tag-firmware` shows each image and how many tags run it, still need it, rejected it or cannot take updates. The image survives restarts.
- The partition sits after `ota_1` in space that was free, so nothing else moves. An AP that got its firmware through `POST /api/ota` still has the old table without it and answers `404` until it is flashed over USB once.
- On the C6 boards the partition is 448 KB (7 models) since 0.5.0 and was 128 KB (2 models) before. An AP updated over the air keeps its 2 slots, which is enough for the 2.9" and the 1.54"; the web page's Flash AP tab gives it the 7 and keeps what it has stored.

## WiFi setup

With no network saved (first start, or after `PUT /api/wifi {"ssid":null}`), the AP opens its own network `openesl-XXXX` with a form at `http://192.168.4.1/setup` (`/` redirects there). The checks, the form and the pages are in `esl_wifi.c` (host-tested); `wifi.c` is the ESP-IDF side.

**The form**

- Pick the network from the menu of networks the AP found (strongest first; a plain `<select>`, since a datalist only showed while typing and phones' sign-in windows never showed it), enter the password, and choose the API token if none is set.
- The AP saves both in NVS (`cfg/ssid`, `cfg/pass`, `cfg/token`) and joins at once.
- Once a token is set, the form asks for it before changing anything, so an open setup network only lets strangers configure an AP that has no token yet. Wrong tokens in the form count in the same lockout as the API (five in a row lock both for 60 s). Set `ESL_WIFI_SETUP_PASSWORD` for WPA2 on the setup network.

**When the setup network opens**

- If the saved network gives no IP for `ESL_WIFI_SETUP_AFTER_S` (180 s), the setup network opens again next to it, so a changed WiFi password can be fixed without a cable. It closes a minute after the AP has joined.
- While it is open the AP retries the saved network every 20 s (joining hops channels, which drops phones on the setup network).
- While it is open the AP is a captive portal (`ESL_WIFI_CAPTIVE`, `main/captive.c`): a small DNS server on 192.168.4.1 answers every name with that address, and any page the AP does not have, asked for by another name, redirects to the form. A phone that joins `openesl-XXXX` then shows its "sign in to network" page with the form in it. The DNS server runs only while the setup network is open.

**The same over the API and USB**

- `GET/PUT /api/wifi` has the same settings. `PUT` also takes `"token"` for a new API token (with or without the network), and `GET` says whether one is set (`"token_set"`, never the token).
- `"hostname"` sets the AP's name on the network, which it gives the router over DHCP and uses for mDNS (`<name>.local`; NVS `cfg/hostname`, `openesl` from `ESL_MDNS_HOSTNAME` until changed). The AP rejoins at once so the router learns it.
- Over the USB port no old token is needed, so a lost token is replaced with `esl_client.py --serial /dev/ttyACM0 wifi --new-token ...`. The web page sets the WiFi and the token over the same cable right after flashing (Flash AP tab, step 3).

## Status screen (boards with an LCD)

For ESP32-C6 boards with a 0.96" 160x80 ST7789 screen, `ESL_DISPLAY` shows four lines, refreshed every 2 s:

```
OpenESL 0.4.0          ch 25     firmware and 802.15.4 channel
9 OK  2 busy  1 bad              the tags as the dashboard shows them: green OK, yellow busy or late, red need attention
192.168.1.40                     white; "Setup: openesl-1A2B" or "Joining <network>" in yellow, "WiFi off" in red
up 3 d 4 h, 9 seen               uptime and tags heard from in the last 10 min; "192.168.4.1/setup" on the setup network
```

It is off by default, so the C6 Super Mini build is unchanged. Build with the screen:

```sh
python build.py c6-supermini-lcd
idf.py -B build-c6-supermini-lcd -p /dev/ttyACM0 flash monitor
```

CI builds the same as `openesl-ap-lcd.bin` (and releases attach it).

- **Pins:** the ones in `boards/c6-supermini-lcd/sdkconfig.defaults` (MOSI 6, SCLK 7, CS 14, DC 15, RST 21, backlight 22) are those of the Waveshare ESP32-C6-LCD layout; they work on the common "ESP32-C6 LCD 0.96 inch ST7789 160x80" board with an SD slot (the SD slot is not used). On other boards, check them against the silkscreen or schematic.
- **Checking the panel:** at start the screen shows a yellow frame around the edge for two seconds: if a side is missing or doubled, change `ESL_LCD_GAP_X`/`ESL_LCD_GAP_Y` (default 1/26, the usual offset of 80x160 panels); wrong colours mean `ESL_LCD_BGR` or `ESL_LCD_INVERT`, upside down means `ESL_LCD_ROTATE_270`.
- **Code:** the text comes from `esl_screen.c` in the tag's small font (`tag/fonts/font_small.c`), host-tested; `ESL_SCREEN_DUMP=dir make` in `test/` writes the test screens as pictures. `display.c` only drives the panel (`esp_lcd`).

## How many tags

`ESL_MAX_TAGS` (menuconfig, default 1000, at most 4096) is the most tags the AP keeps. The table starts empty and grows 32 slots at a time as tags turn up. What each tag costs:

- **RAM:** 112 bytes per slot (`sizeof(esl_tag_t)`): 112 KB at 1000. 24 of them are the signal history of the last 8 POLLs (`ESL_LINK_HIST`; 32 POLLs and 160 bytes per slot on boards with PSRAM, set from `psram_mb` in `board.json`), which is in RAM only and starts empty after a restart. A tag's content (text and layout name) is not in RAM: it is read from NVS when the AP draws the tag's image or the API shows it. The boot log ends with `free heap N bytes, tag table S slots of 112 bytes`.
- **The C6's limit, about 400 tags:** the table stops growing while it would leave less than 40 KB of internal RAM free, or 16 KB at the lowest it has been since boot (`TABLE_RESERVE` and `TABLE_LOW_MARK` in `main/store_nvs.c`).
  - Measured on hardware: a C6 on 0.9.2 with WiFi, the dashboard and Home Assistant reading `GET /api/tags` stopped at 416 (13 chunks). The estimate before that was 550.
  - Since the second check counts the lowest point since boot, one peak (two `GET /api/tags` at once with their 23 KB buffers, a TLS handshake to an https webhook, an OTA upload) can stop it lower until the next restart. The log line `no room for more tags (free heap N bytes, lowest M)` says which of the two it was.
  - `max_tags` in `GET /api/tags` is `ESL_MAX_TAGS`, not this limit, so the dashboard shows "416 of 1000" with "full" next to it. Tags that already have a slot always come back at boot.
  - A new tag that finds no room is not added (`"table_full": true` under `"ap"` in `GET /api/tags`, shown on the dashboard and the LCD, and logged once), and a new tag with content takes the slot of the longest-unseen tag without content or settings.
- **The C5 with PSRAM** keeps the table in PSRAM. Finding a tag is a linear search, so measure the POLL reply time there before going far past 1000 tags.
- **NVS:** up to about 400 bytes per tag with content, settings and its last poll (three blobs, 32-byte NVS entries), plus one layout file of up to 8 KB per tag model that has one (in RAM too: a model without a file holds none) and up to about 160 bytes per waiting scheduled entry (40 KB at the default 256, "Scheduled content"). The NVS partition is 468 KB, so about 1000 tags with content fit. When it is full, `PUT /api/tags` answers 507 `no room to save it (NVS full)` and the tag keeps the content it had (settings are not checked that way yet: they stay in RAM until a restart).
- **`GET /api/tags?since=`** (only the tags that changed, for Home Assistant): 12 bytes per slot, a CRC of each tag's row, when it last changed and which tag it was, allocated 32 slots at a time on the first such read (about 2.4 KB at 200 tags). Each such read renders every row once more to take its CRC, without a buffer for it. Every poll changes a tag's row (last seen, signal), so the saving depends on the tags' `poll_s` against the client's interval: with `poll_s` 600 and a read every 120 s about a fifth of the tags are in each reply, with the built-in 60 s nearly all of them.
- **API replies:** `GET /api/tags` is streamed (HTTP chunks, `+` pieces on the USB port) through one 23 KB buffer per request, so it does not grow with the table. So is the webhook's report (a chunked POST through a 2 KB buffer). A batch (`PUT /api/tags`) is still at most 50 tags.
- **Radio:** a tag's POLL exchange takes 3-6 ms on the air, and tags send without listening for a free channel first (one retry after 2-10 ms). With the default 60 s interval, 64 tags keep the channel busy 0.5 % of the time and about 1 % of first POLLs collide, 200 tags about 3 %, 1000 tags about 15 % (the retry catches most). Beyond that: a longer interval, more APs on different channels, or CCA on the tag.

## Setup form and /

`http://openesl.local/` leads to the dashboard, or to the setup form (`/setup`) while no network is saved. The setup form has the dashboard's look (`esl_page.c`: its header, colours and cards; it links the dashboard's `style.css` when that is in flash, and carries a small copy of the rules it needs with the light colours as fallback). The dashboard is the one place for the tags: firmware 0.9.2 and older also had a read-only status page at `/`, which is gone.

## Dashboard on the AP

`http://openesl.local/dashboard` is the web page's Dashboard tab, served by the AP itself: the AP's state and WiFi, every tag with its screen as the AP draws it and what needs attention, and the firmware card (AP OTA and tag firmware: the latest release, fetched from the web page, or a file). A page on https (GitHub Pages) may not call the AP's plain http API, which is why the page on the web needs USB or the bridge in `tools/esl-client`; a page that comes from the AP may. It asks for the API token once and keeps it in that browser for that address (localStorage). The setup form links to it, and `/` leads to it.

**How it is packed.** The files are not a copy: `main/webui.py` takes the `<main id="tab-dashboard">` part of `web/index.html`, `web/css/style.css` and the dashboard's modules from `web/js/` (`apdash.js` starts it) at build time, gzips them (about 45 KB) into a C table in flash, and `http_api.c` serves `/dashboard` and `/ui/...` with `Content-Encoding: gzip`. No RAM is used for them. `ESL_WEB_DASHBOARD` in menuconfig turns it off. A change to the dashboard on the web page reaches the AP with its next firmware.

**The Design tab on boards with room.** Each tab is a module (`MODULES` in `main/webui.py`), and the board's Kconfig picks the ones its firmware has room for. A board with flash and PSRAM to spare (`s3-n16r8-c6`, `c5-wroom-1u-n16r8`) also turns on `ESL_WEB_DESIGNER`: the page then has the Design tab next to the Dashboard (`js/aptabs.js` switches them, `#design` in the address opens it). There the designer opens the layout file stored on this AP for each model (`GET /api/layouts/{model}`), *Save to AP* writes it back, *Reload from the AP* drops changes made in the browser, and *Send to tag* works as on the web page; the token is the Dashboard's. Its renderer (WebAssembly, `render-<build>.js/.wasm` per tag model, about 45 KB gzipped each) is packed too, at `/ui/wasm/`, built from the same sources as the firmware: the preview and the checks match what this AP draws, and the tab works without the internet. Building such a board therefore needs Emscripten 3.1.74 and `python web/build.py --wasm` first (see Build and flash). The USB flashers stay on the web page, since a browser only allows Web Serial on https.

## Tag model in POLL

Byte 11 of POLL, formerly reserved and always 0, is the tag model (`ESL_POLL_OFF_MODEL` in `shared/proto.h`): 0 = unknown, 1 = 2.9", 2 = 1.54". Firmware that still sends 0 works as before and shows `"model":null`. Bytes 12-13 are the settings version `cfg_ver` (see "Tag settings"); tag firmware that downloaded layout files sent its layout file version in bytes 14-17, which the AP ignores.

## Configuration

`idf.py menuconfig` -> «OpenESL AP» has:

- **WiFi and the setup network:** `ESL_WIFI_SETUP_AFTER_S`, `ESL_WIFI_SETUP_PASSWORD`, `ESL_WIFI_CAPTIVE`, and the mDNS name (`openesl`).
- **Token:** `ESL_API_TOKEN`, a token built into the firmware, used when NVS has none. There is no default, and with no token every API request gets `401`.
- **Radio:** channel (`ESL_CHANNEL`, 25), PAN ID (0x4553), TX power (`ESL_TX_POWER_DBM`, 10; about 13 is the EU limit for 802.15.4), the radio mode (below; `ESL_STUB_TAGS`, `ESL_STUB_INTERVAL_S` for Stub).
- **Tags:** `ESL_NEXT_POLL_S` (the built-in default interval; 0 = the tags keep their own), max tags.
- **Features:** the API over USB (`ESL_SERIAL_API`), scheduled content (`ESL_MAX_SCHEDULED`, `ESL_NTP_SERVER`), health and webhook (`ESL_HEALTH_PERIOD_S`, `ESL_WEBHOOK`), data sources (`ESL_DATASOURCES`, on for the S3 boards; [docs/data-sources.md](../docs/data-sources.md)), OTA (`ESL_OTA`), the LCD (`ESL_DISPLAY`, `ESL_LCD_*`) and, off by default, SoluM's stock-firmware protocol (`ESL_SOLUM_STOCK_TAGS`, `ESL_SOLUM_STOCK_GW_ADDR`; see "SoluM stock-firmware tags").

What can change at run time:

- `PUT /api/config` overrides the interval, the transmit power and the channel (`poll_s`, `tx_power`, `channel`, kept in NVS). A new channel goes to the tags in their CONFIG first, and the AP moves once they have it ([docs/protocol.md](../docs/protocol.md#changing-the-channel)).
- SSID, password and token can be overridden in NVS (namespace `cfg`, keys `ssid`, `pass`, `token`), which the setup page and `PUT /api/wifi` write.

Radio modes:

- `AP`: normal.
- `Sniffer`: writes every frame on the channel to the USB port as an `@SNF` line, does not answer, no WiFi. `ESL_SNIFFER_HOP_MS` > 0 hops through channels 11-26 instead, that many ms per channel, and stays 10 s on a channel where it heard a frame, for finding a device whose channel is unknown (see [docs/solum-remote.md](../docs/solum-remote.md)). The channel and the hopping can also be set from the USB port while it runs. `python build.py --sniffer <board>` builds it without menuconfig, and `tools/sniffer/sniff.py` reads it ([docs/radio-sniffer.md](../docs/radio-sniffer.md)).
- `Stub`: simulated tags `00000000FAC70001`..., for testing the API with curl with no tags; their frames go through the same `esl_radio_handle()` as real ones, and they download images like the tag firmware does.

## Watchdog

The ESP-IDF task watchdog restarts the AP when a watched task has not checked in for 10 s (`sdkconfig.defaults`). It watches the idle task, the radio task (`radio_ieee802154.c`, or the stub task in `radio_stub.c`) and the serial API task (`serial_api.c`). Each of these waits at most a second for work before it checks in again, so only a task that is stuck (a lock never released, a driver call that never returns, a loop that never yields) trips it. The HTTP server task belongs to ESP-IDF and is not watched. After such a restart `GET /api/tags` shows `"reset":"task_wdt"` under `"ap"`, and the tag table and content come back from NVS.

A `sdkconfig` made before this change keeps its old watchdog settings (no restart, only a log line); delete it or set them in menuconfig (Component config -> ESP System Settings).

## Notes

These are notes from development. Some may be out of date; the code and the tests are the reference. The original plan for the AP, with notes on what came of it, is in [docs/history/ap-firmware-plan.md](../docs/history/ap-firmware-plan.md).

**Status (November 2026).** The core, the HTTP API (layout files, per-tag settings, the setup form), the radio receive path, images and CONFIG to the tags are written, and the host tests pass: 16354 checks, 0 failures (also with the sanitizers CI uses, `SAN=1`). The tests run whole rounds on the air with a fake tag: client → API → store → 802.15.4 frame → fake tag → next POLL, including AP restarts from (fake) NVS, images sent block by block and settings sent with CONFIG. The ESP-IDF part (`main/`) builds without warnings with ESP-IDF v5.5.5 in all three radio modes (AP, sniffer, stub). For what has been tried on real hardware, see the [main README Status](../README.md#status) and the [release notes](https://github.com/mathiasbk/openESL/releases).

**Open points.**

- **Tested on hardware (ESP32-C6 Super Mini, ESP-IDF v5.5.5, 1.54" jig tag):** the end-to-end path and WiFi, see "Results on hardware" in [docs/history/work-plan.md](../docs/history/work-plan.md). CONFIG and per-tag settings are not tried on hardware yet.
- **WiFi on the jig's C6 Super Mini:** it was not dead but turned off by 802.15.4 until coexistence was switched on (v0.3.1); it now joins the network, does NTP and serves a tag. The board's chip antenna still hears the router at only -75 to -85 dBm where a PC hears -65, so place it near the router, on a USB extension cable away from the computer's USB 3 ports.
- **Battery in POLL:** the 1.54" tag reports 0 mV (= unknown), since its panel does not answer the voltage-detector reads; see issue #4.
- **Another model** is described in `shared/models.json` (see [Adding hardware](../wiki/developers/Adding-hardware.md) in the wiki).
- **Validation per model (A13):** layout files are checked against the model's screen and what the AP can draw, and named content against the tag's model. The text limit (256 bytes with the length bytes, 255 in one field) is the same for both sizes; there is no other per-field or per-line length check (the AP shrinks and truncates text that does not fit).
- **Tag settings:** the tag firmware keeps CONFIG in flash (`hal_store_*`), so a restarted tag uses its settings at once; the fake tag does not (it reports `cfg_ver` 0 after a restart and gets one extra CONFIG, which the tests rely on). The fake tag and `radio_stub.c` do not sleep per tag; the stub still polls all simulated tags every `ESL_STUB_INTERVAL_S`.
- **WiFi setup** (setup network, `/setup`, `PUT /api/wifi`, the captive portal) is host-tested and builds, but not tried on hardware yet.
- **OTA (A10)**: writing a slot and the restart into it work on the Super Mini (2026-10-15, both ways between 0.2.0 and 0.2.91, from the web page); the rollback of a broken image is not tried on hardware yet.
