# Dashboard

The dashboard shows the AP's state and every tag, refreshed every 10 seconds.

![The dashboard](https://raw.githubusercontent.com/mathiasbk/openESL/master/docs/images/web-dashboard.png)

## Opening it

- **Over WiFi:** `http://openesl.local/dashboard` (or the AP's IP address). The AP serves it itself. It asks for the API token once. An AP with room for it also has the Design tab there, with the [tag designer](Tag-designer#getting-it-onto-the-ap) working on the layouts stored on that AP.
- **Over USB:** the [Dashboard](https://mathiasbk.github.io/openESL/#dashboard) tab on the web page, with the AP plugged into the computer.
- **Through the bridge (for developers):** `python3 tools/esl-client/esl_client.py --url http://openesl.local --token <token> serve`, then choose **Bridge (advanced)** on the web page and connect to `http://localhost:8080`.

The web page on GitHub cannot call the AP over WiFi by itself, since a page on https may not call a plain http address on your network. That is why it uses USB, or opens the AP's own page.

When the designer sends a layout file with **Open my AP**, it shows up at the top of the AP's own dashboard, to check and save. See [Getting layouts onto the AP](Getting-layouts-onto-the-AP).

## What it shows

A menu shows one part of the dashboard at a time: **Tags**, **Layouts**, **Data sources**, **Firmware**, **Access point** and **Settings**. It is on the left on a computer, and at the bottom of the screen on a phone. Each entry says in a few words how its part is doing, and has a badge when it needs a look: a red number for tags that need attention, an arrow when the page has newer firmware for the AP, and **!** when tags show a layout the AP does not have. Layouts and Data sources are in the menu only when the AP has them. Each part has its own address, such as `http://openesl.local/dashboard#dashboard/firmware`, to bookmark it.

- The AP: firmware, uptime, why it last restarted, radio channel, poll interval, time, schedule and WiFi. On an ESP32-S3 AP also its C6 radio: when the AP last heard it, or how long it has been gone.
- A red line at the top when an ESP32-S3 AP has lost contact with its C6 radio for 30 seconds, with what to check. Until it is back the tags hear nothing from the AP ([Health and webhook](Health-and-webhook#lost-radio)).
- Four figures that also filter the table: tags, need attention, busy or late, scheduled.
- Every tag: its screen as the AP draws it, last and next check-in, signal, battery, firmware, and what it is waiting for or what is wrong.

### Signal

The Signal column shows how the AP heard the tag's last 8 check-ins (32 on an AP with PSRAM) as small bars: taller is stronger. A red mark is a check-in the tag made but the AP never answered, an amber mark one that got through only on the tag's second try. Next to the bars is the last signal in dBm, and hovering shows the weakest and average signal, and how many check-ins were lost or needed a retry. Click the bars (on a phone, the dBm in the line under the tag) for a bigger chart under the row, with a dBm scale and the −85 dBm line; it stays open while the page refreshes, until you close it. The tag is marked **weak** when the AP hears it below about −85 dBm on average, or when check-ins are lost, or a quarter of them need a retry: that tag is close to the edge of the range, often before it drops out. The history is kept in the AP's memory only, so it starts empty after the AP restarts.

## Layouts

The **Layouts** page shows what the AP can draw, for each tag size. Its entry in the menu says how many layouts the AP has and how many more can be sent, and has a **!** when tags use one the AP lacks.

- **On the AP:** the built-in `price` and `text`, and every layout in the AP's layout file, drawn as the AP draws them, with how many tags show each one. One no tag uses can be removed. **Edit** opens it in the designer, where the page has one (the web page and APs with the designer built in).
- **Can be sent to the AP:** the ready-made layouts of the [template library](Tag-templates) the AP does not have yet. **Send to AP** adds one to the AP's file at once.
- A warning when tags use a layout the AP does not have (they keep their old picture), with **Send it** when the library has it.

Click a layout to see the data it needs: its fields in the order a client sends them, each with a box to type in. Pick a tag and **Send to tag** sends them straight from the browser; it asks first when the tag already shows something. Under the form is the same request to copy for curl, plain JSON, a CSV for `esl_client.py sync`, and Home Assistant, with what you typed in it. The tags that show it are listed at the bottom. The designer has the same panel behind the **API** button of each layout.

![The Layouts page with the panel for a layout](https://raw.githubusercontent.com/mathiasbk/openESL/master/docs/images/web-layouts.png)

On the AP's own page the pictures and the library come from the web page, so they need internet. Without it the page lists the layouts by name only.

## Doing things to many tags

Tick tags in the table to:

- **Send text** with the `text` layout: the AP's address and WiFi, the tag's own info, today's date, or your own four lines. Words in braces are filled in per tag, such as `{mac}`, `{battery}`, `{date}` and `{ap_ip}`. With the date in it, the next days are scheduled so the tag changes date at midnight by itself.
- **Send a picture:** drop, paste or choose a PNG or JPG of any size. It is cropped to the tag's screen (or fitted whole, or stretched), and can be zoomed, moved by dragging the preview, turned, and made lighter or darker. The browser turns it into black and white, dithered for photos or not for drawings and text, and the preview shows exactly what the tag will show, one per tag model ticked. The tags get it at their next poll, as with text. Which access points take pictures: [What each board has](Access-point-boards#what-each-board-has).
- **Send firmware** to the tags that need it ([Updating tags](Updating-tags)).
- **Forget** tags: removes them from the AP. A tag that still polls comes back as a new one.

## Settings

**Settings** (the last entry in the dashboard's menu) changes the AP while it runs, without esl-client. It has its own menu of groups, one shown at a time:

- **General:** the AP's name (`NAME.local`), the time zone (for dates and local times the AP fills in itself), the language of dates on tags (English or Norwegian, for the AP's date fields and the dates *Send text* writes; AP firmware 0.11.0 or newer) and how often the tags check for news (the poll interval for all tags). **Save** and **Undo** show up once something differs from what the AP has, and save the whole group at once. **Set it from this computer** shows when the AP's clock is unknown or wrong, for an AP that cannot reach a time server.
- **Hours:** night mode (the tags check less often at night, to save battery) and an update window (new content goes out only in a daily window, for example before opening), in the AP's time zone ([Access point settings](Access-point-settings#while-it-runs)). AP firmware 0.11.0 or newer; the tab is not there on older firmware.
- **Network:** the WiFi network the AP is on (**Change network …** to join another), the webhook where the AP posts its health report ([Health and webhook](Health-and-webhook)), and the time server (NTP).
- **Radio:** the radio's transmit power, with the EU limit for each kind of antenna ([Access point settings](Access-point-settings)). Only on an AP with a radio.
- **Security:** a new API token. This page uses it at once; other apps that call the AP need it too.
- **Backup:** download a backup file, or put one back ([Backup and restore](Backup-and-restore)).

Every AP board has the Settings page, on the AP's own dashboard and over USB. The time zone and NTP server need AP firmware 0.9.0 or newer; the rest works on older firmware too ([What each board has](Access-point-boards#what-each-board-has)).

## Health and webhook

The "need attention" figure comes from the AP's health report. To get told about problems without keeping the dashboard open, see [Health and webhook](Health-and-webhook).
