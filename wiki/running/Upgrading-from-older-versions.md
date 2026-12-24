# Upgrading from older versions

Most releases are just [update the AP](Updating-the-access-point), then [update the tags](Updating-tags). Every release lists short upgrade instructions at the end of its [release notes](https://github.com/mathiasbk/openESL/releases), and this page has them too.

The usual order:

1. Take a backup (`esl_client.py backup ap.json`).
2. Update the **AP** over the air. Do not flash it with "Erase" ticked: that wipes the tags, layouts, token and WiFi.
3. If your AP is an ESP32-S3 with a C6 as its radio: flash the C6 only when the release says its radio changed.
4. Update the **tags** last, one of each model first, then a few more, then all. They keep working on the old firmware meanwhile, so with many tags this can take days.

## Skipping releases

Go straight to the newest release: you do not have to install the ones in between. Do the steps of each release you skip, in one pass. From 0.5.x to 1.0.1, for example:

1. Backup, then the AP to 1.0.1 over the air, then **a new backup** (only a backup made on 0.11.0 or newer holds the AP's id). It keeps `openesl.local`.
2. An S3 with a C6 over WiFi: flash that C6 to 1.0.1 together with the S3. The C6 radio of an S3 on a cable keeps working. Flash it once more from the Flash AP tab if you want to update it over the cable from now on (0.8.2), or if it is the one with the 0.96" screen and its colours are wrong.
3. The tags to the tag firmware of the 1.0.1 release (never 0.9.0), one of each model first.
4. Use the new layout elements (icons, lines, QR codes, rounded boxes) and pictures only when you will not go back to 0.5.x: a 0.5.x AP refuses such layout files. Change the radio channel only once every tag runs 0.9.2 or newer. Use font files, turned text, more than 6 fields and several radios over WiFi only once the AP will stay on 0.10.0. Use ellipses, circles, triangles, polygons and the new data sources only once the AP will stay on 0.11.0.

## From 1.0.0 to 1.0.1

Update the AP over the air; nothing has to be set. The tag firmware 1.0.1 is built from the same code as 1.0.0, so tags on 1.0.0 need no update.

- A Bluetooth AP you built yourself from 1.0.0 needs one flash over USB from the Flash AP tab ("C6 for Bluetooth tags"). It keeps its WiFi, tags and settings, and its dashboard updates it after that. Never send it the 802.15.4 image (`openesl-ap-esp32c6-<version>-ota.bin`).
- An ESP32-S3 AP also serves Gicisky Bluetooth tags after the update, next to its 802.15.4 tags. Every Gicisky tag it hears is added to its tag list.
- A C6 radio (on a cable or over WiFi) needs no update, unless you want SoluM tags on their original firmware on an S3 + C6: then take the radio update the Firmware page offers.
- A Gicisky tag's LED can be flashed from the dashboard (**Flash LED**) or from Home Assistant (`openesl.led`, integration 0.7.0).
- Going back to 1.0.0: an 802.15.4 AP goes back over the air; a Bluetooth AP needs a USB flash.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-100-to-101).

## From 0.11.0 to 1.0.0

Take a backup, update the AP over the air, then roll out the new tag firmware, one tag of each model first. Nothing has to be set after the update, no tag draws again, and a C6 radio needs nothing.

- The new tag firmware draws on 1.54" tags with a UC-type display (some 2017 tags that showed "drawing failed").
- Up to 64 tags can be chosen for new tag firmware (was 16), and a tag that has installed it gives up its place.
- A Linux AP can be updated from the Firmware page of its dashboard.
- `esl_client.py --serial COM8` works on Windows after `pip install pyserial`.
- New and experimental, as AP firmware you build yourself: SoluM tags on their original firmware, without flashing ([Tags without flashing](Tags-without-flashing)), and the Gicisky 2.9" Bluetooth tag ([Gicisky 2.9" BWRY](Gicisky-2.9-BWRY)).
- Going back to 0.11.0: tags that only check in (no content or settings of their own) lose their last-seen time and show up again at their next check-in; a 0.11.0 AP sees at most 16 chosen tags.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-0110-to-100).

## From 0.10.0 to 0.11.0

Take a backup, update the AP over the air, then **take a new backup**: only a backup made on 0.11.0 holds the AP's id. If your AP is an ESP32-S3 with a C6 over WiFi, **flash the C6 to 0.11.0 together with the S3** (Flash AP tab, without "Erase"). A C6 on a cable needs nothing. Then roll out the new tag firmware, one tag of each model first. No tag draws again after the AP update.

- Every AP now has an id, and tags on the 0.11.0 firmware are answered only by their own AP, so with several APs a tag no longer ends up with a neighbour ([Why tags stay connected](Why-tags-stay-connected)). Tags on older firmware are answered by every AP as before.
- Moving to a new AP board: turn the old AP off before you restore its backup onto the new one. After the restore the new AP has the old AP's id, so the tags stay with it. A freshly flashed AP without a backup takes the old AP's tags by itself for 14 days, each once it has heard no answer for an hour.
- An S3 whose C6 over WiFi is older than 0.11.0 leaves its own tags "settings pending"; `GET /api/health` lists it under `old_radios`.
- The 0.11.0 tag firmware keeps the old picture until a new one is fully downloaded.
- Update every AP: on 0.10.0 or older, the published renderer in a C6's dashboard can read the API token.
- New: circles, ellipses and polygons in layouts; a one-off design on a tag; one date language for the AP under Settings, General (English also gives prices with a decimal point; switching to or from English redraws every tag whose layout formats numbers once). Dates stay as they were until you choose a language. On an S3 or C5 AP (not a C6): data sources for a picture from a URL, the Norwegian electricity price, a countdown, news headlines and calendar events. The Home Assistant integration 0.5.0 can draw a design on one tag and needs this AP release for that.
- The Linux AP (`openesl-ap`) can update itself since 0.11.0: `POST /api/ota` with the release binary, and it goes back to the old program if the new one does not start. The first update from an earlier build is still by hand (stop it, replace the binary, start it). A Linux AP installed as a systemd service now starts through `openesl-ap-run`, with the binary in `/var/lib/openesl-ap/` (the release carries `openesl-ap-run` and `openesl-ap.service` too): move the binary there and install the script and the new unit file as [docs/linux-ap.md, "Updating"](https://github.com/mathiasbk/openESL/blob/master/docs/linux-ap.md#updating) describes. An AP started some other way, such as your own start script, works as before but answers 501 to `/api/ota`. Updating under systemd has not been tried on a real host yet.
- Going back below 0.11.0: first remove ellipses, circles, triangles and polygons from your layout files, and note your data sources: an older AP that finds one of the new types starts without any, until it is back on 0.11.0. Take a C6 over WiFi back together with the S3. A tag taken back below 0.11.0 starts with its built-in settings and finds the AP again by itself; below 0.9.0 it cannot, unless the AP is on channel 25.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-0100-to-0110).

## From 0.9.2 to 0.10.0

Update the AP over the air. That is all you have to do: tags on 0.9.2 work with it as before, and neither C6 radio needs flashing. The new tag firmware is optional and safe to roll out slowly, so tags that are out of range during the update keep working.

- New on the AP: [font files](Font-files) made in the browser, text turned 90°, 180° or 270° in layouts, up to 16 fields and 256 bytes of text per tag with fields by name, a calendar template for Home Assistant, and up to four C6 radios over WiFi per S3 (not tried with several C6 boards on hardware yet). Only tags on 0.9.0 or newer can move to a second radio; older tags stay with the first.
- `http://openesl.local/` opens the dashboard; the old read-only status page is gone. The web page has a light/dark/auto button and the designer works on a phone.
- An S3 that loses contact with its C6 radio for 30 seconds says so in the dashboard, `GET /api/health` and the webhook. The Home Assistant integration 0.3.0 shows it as a radio sensor and a repair; it needs this AP release for that.
- The 0.10.0 tag firmware keeps its screen when it hears no AP for two hours and draws a small crossed-out signal mark in the top right corner, instead of replacing the screen with "No AP found". Roll it out one tag of each model first ([Updating tags](Updating-tags)).
- The Home Assistant integration 0.4.0 sends fields by name and needs this AP release.
- Going back to 0.9.2: the AP keeps everything, but skips layout files that use a font file, turned text or more than 6 fields until you upload ones without them, and forgets content with more than 6 fields or 96 bytes of text. The tags keep their screen. With several radios over WiFi, unplug all but one C6 first.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-092-to-0100).

## From 0.9.1 to 0.9.2

0.9.2 takes pairing and the radio key out again: a paired tag that loses its AP's key could only be brought back in the flashing jig, which is too big a risk for a site with many tags. Everything else from 0.9.0 and 0.9.1 stays (channel, signal history, battery saving, date fields, whole-kroner prices).

1. **First unpair every paired tag** while the AP still runs 0.9.1 and has its key: turn "Only paired tags" off, tick the tags with a lock in the dashboard and click Unpair, and wait until the lock is gone. A tag that is still paired when the AP runs 0.9.2 gets no answer. The AP keeps the key, so put it back on 0.9.1 over the air (never with "Erase"), unpair the tag and update again; only without the key is the flashing jig left.
2. Update the AP over the air, then the tags to the 0.9.2 tag firmware, one of each model first. A tag updated from 0.9.0 or 0.9.1 forgets its stored settings once and gets them again at its next check-in.

Tags that were never paired (all tags on 0.8.2 or older) need nothing special. Backups made by 0.9.0 or 0.9.1 restore as before; the radio key in them is ignored.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-091-to-092).

## From 0.9.0 to 0.9.1

Update the tags; the AP and the C6 radio have not changed. **Every tag on 0.9.0 firmware should get the 0.9.1 tag firmware:** with 0.9.0 the screen could come out grey and half drawn, with the old image showing through, while the dashboard said it was shown. The update goes over the air as usual, one of each model first ([Updating tags](Updating-tags)), and each tag draws its screen again by itself right after. Its settings, radio key and channel stay. Tags still on 0.8.2 or older go straight to 0.9.1: never give tags the 0.9.0 tag firmware.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-090-to-091).

## From 0.8.2 to 0.9.0

Update the AP, then a few tags for some days, then the rest; any order works, and old and new talk to each other. With an S3 and a C6 over WiFi, flash the C6 too if you want to change how long a tag waits without the AP, or change the radio channel (below). Pair tags and change the channel only after that, when every tag runs 0.9.0.

- Tags could be paired with the AP. 0.9.2 takes pairing out again (above).
- The dashboard's Signal column shows the last check-ins of each tag as bars, with lost check-ins and retries marked ([Dashboard](Dashboard#signal)). Tags need the 0.9.0 tag firmware for the lost and retried check-ins; older ones show the signal the AP hears only.
- The 0.9.0 tag firmware saves battery: it measures its battery less often, and after a day without the AP checks only once an hour. Such a tag can take up to an hour to show up when the AP comes back. `PUT /api/tags/{mac}/config` takes `long_after_min` and `long_poll_s` ([Access point settings](Access-point-settings)). It also slept while the screen changed, which 0.9.1 takes back (above).
- A C6 access point holds about 510 tags instead of 700, since each tag's signal history and radio security take memory.
- A tag updated to 0.9.0 uses the built-in settings until its next check-in, then gets its own again.
- The radio channel can be changed under **Settings → Radio** ([Access point settings](Access-point-settings)). Only tags on 0.9.0 follow the AP to a new channel, so update every tag (and a C6 over WiFi) first: the AP refuses to move while it hears an older tag. Before going back to 0.8.2, set the channel back to 25.
- Prices can be shown in whole kroner with `,-` (`199,-`) in the designer. Use it only once the AP will stay on 0.9.0: an older AP refuses such a layout file.
- Layouts can show today's date or week number with date fields in a fixed text, such as "Week {week}" ([Layout elements and limits](Layout-elements-and-limits)). Use them only once the AP runs 0.9.0: an older AP shows `{week}` as written.
- Going back to 0.8.2: the AP answers every tag unsigned again, and paired tags get no answer until it is back on 0.9.0. A tag that goes back to older firmware forgets its key; turn "Only paired tags" off first.
- An S3 with a wireless C6 cannot pair tags yet.
- **Many tags?** Updating the AP is safe: it keeps every tag, and tags on older firmware work as before. Three later steps can leave a tag that only the flasher brings back, so take them slowly or not at all: pairing (a paired tag answers only an AP with its key, so keep the backup and never flash the AP with "Erase" without restoring it), changing the channel, and the new tag firmware (give it to a few tags for some days first).

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-082-to-090).

## From 0.8.1 to 0.8.2

Update the AP. The tags' firmware has not changed. Going back to 0.8.1 keeps everything on the AP, and the radio sends at the built-in power again (a C6 over WiFi on 0.8.2 only after it restarts).

- S3 with a C6 on a cable: the S3 can now update the C6 radio over the cable, from the dashboard (the **Radio** line under Firmware) or with `esl_client.py ota openesl-ap-radio-esp32c6-<version>-ota.bin --wait`. The C6 needs one more flash over USB first, from the [Flash AP](https://mathiasbk.github.io/openESL/#ap) tab; until then it keeps working as before. See [Updating the access point](Updating-the-access-point). Going back to an older radio firmware needs the Flash AP tab over USB.
- The radio's transmit power can be set in the dashboard's Settings, under Radio ("Radio transmit power"), or with `esl_client.py config --tx-power 13`. Nothing changes until you set it. In the EU, stay at 13 dBm or below (less with an antenna that has gain); the dashboard warns above that. With an S3 and a C6 over WiFi, flash the C6 too for it to take the setting: in the [Flash AP](https://mathiasbk.github.io/openESL/#ap) tab pick "S3 + C6 over WiFi", skip the S3 and flash the C6 without "Erase".
- "Last seen" in the API and dashboard no longer jumps to a huge number when a tag checks in while the AP answers.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-081-to-082).

## From 0.8.0 to 0.8.1

Update the AP. The tags' firmware has not changed, and neither has the C6 radio of an S3 on a cable. Going back to 0.8.0 keeps everything.

- Tags no longer keep polling every 2 s after an AP restart when the global poll interval is 0.
- A tag in the middle of a firmware or picture download comes back after 5 s for the rest, so a firmware update takes minutes instead of four poll intervals.
- Tags that stayed "new content waiting", often many at once after a new AP, new tags or a new layout file, now get their screen. The AP answered them too late while it drew the screen; now it tells them to come back in 2 s and draws it in the meantime. Nothing to do on the tags.
- S3 with a C6 over WiFi: flash the C6 too for the faster downloads. In the [Flash AP](https://mathiasbk.github.io/openESL/#ap) tab pick "S3 + C6 over WiFi", skip the S3 and flash the C6 without "Erase". It keeps its WiFi.
- `esl_client.py --url` works without `http://`, and there is a page on [moving to a new AP](Moving-to-a-new-AP).

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-080-to-081).

## From 0.7.x to 0.8.0

Update the AP. The tags' firmware has not changed, and neither has the C6 radio of an S3 on a cable. Going back to 0.7.0 keeps everything.

- The AP now checks every tag's content against its layout file, at start and when you upload a file. A tag whose barcode, QR code or number does not fit its box keeps what it shows and gets nothing new until it gets content that fits, or a layout file it fits: look for a content error in the dashboard (or `content_error` in `GET /api/tags`) after the update. Before 0.8.0 such a tag showed the code blank.
- S3 with a C6 over WiFi: the C6 can now send a browser that opens its address to the S3's dashboard. Optional: in the [Flash AP](https://mathiasbk.github.io/openESL/#ap) tab pick "S3 + C6 over WiFi", skip the S3 and flash the C6 without "Erase". It keeps its WiFi.
- The designer has a [template library](Tag-templates). On the AP it fetches the templates from the internet.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-07x-to-080).

## From 0.6.x to 0.7.0

Update the AP only. The tags' firmware has not changed, and neither has the C6 radio of an S3 (on a cable or over WiFi). Going back to 0.6.0 keeps everything.

- A new AP is called `openesl-xxxx.local` on the network, where xxxx is the four digits of its setup network. That way two new APs on one network each get their own name.
- An AP that already has its WiFi saved keeps `openesl.local`, so bookmarks and Home Assistant keep working. If you have two of those on one network, they still share the name: rename one with "Name" in the WiFi card, or with `esl_client.py --serial <port> wifi --hostname openesl-s3`.
- The [Flash AP](https://mathiasbk.github.io/openESL/#ap) and [Flash tag](https://mathiasbk.github.io/openESL/#tag) tabs are now step-by-step guides. Flashing an AP that runs OpenESL keeps its data, unless you tick "Erase": then it is a new AP, called `openesl-xxxx.local`, so change the address in Home Assistant or give it its old name back.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-06x-to-070).

## From 0.5.x to 0.6.0

Update the AP first, then the tags, as usual. Either order works here: old and new tags and APs still understand each other.

- Layouts get lines, rounded and open boxes, icons and QR codes. After the update the AP sends every tag that uses a layout file its screen once more. QR codes now keep a blank border inside their box, so a QR box holds a little less than before.
- Images can go to 0.6.0 tags with a new code that is often shorter, so they arrive faster.

**Going back** to 0.5.x: a 0.5.x AP refuses at start a layout file that uses icons, lines, QR codes or the new box options, and that model has no layouts until a file without them is uploaded. Pictures put on tags through the API are dropped too, though the tags keep showing them. Update the AP to 0.6.0 again and they come back, unless you uploaded a layout file or sent content to those tags in the meantime. The backup keeps the pictures as well. Take a backup (`esl_client.py backup ap.json`) before updating.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-05x-to-060).

## From 0.4.x to 0.5.0

In 0.5.0 the AP draws every screen and sends it to the tag as an image. Before, the tag drew the text itself.

1. Take a backup (`esl_client.py backup ap.json`), then update the **AP first**. A 0.5.0 AP still sends firmware to 0.4.x tags.
2. Then update the tags, one of each model first. Until then they keep the screen they show, and the dashboard says they cannot show images.
3. Do not update tags before their AP: a 0.4.x AP cannot send 0.5.0 tags new screens.
4. Optional, C6 boards: flashing once from the [Flash AP](https://mathiasbk.github.io/openESL/#ap) tab (it keeps what the AP has stored) gives room for 7 tag models instead of 2. Two is enough for the 2.9" and the 1.54".

**Going back** from 0.5.0 means the AP and the tags together. A 0.4.x AP holds at most 256 tags, and refuses layout files that use the larger limits of 0.5.0.

Every detail: [docs/release.md](https://github.com/mathiasbk/openESL/blob/master/docs/release.md#upgrading-from-04x-to-050).

## Tags flashed before 0.3.0

They have no bootloader, so they cannot take updates over the air. Flash them once more in the jig ([Flashing tags](Flashing-tags)); after that, updates go over the radio.
