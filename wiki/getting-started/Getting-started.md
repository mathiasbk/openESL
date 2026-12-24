# Getting started

Everything is done from the web page at **[mathiasbk.github.io/openESL](https://mathiasbk.github.io/openESL/)**, which always serves the latest release. You need the [hardware](What-you-need) and Chrome, Edge or Firefox 151+ on a computer.

Four steps on the web page and one test request take you to the first tag. Words you have not seen before are in the [Glossary](Glossary).

## 1. Flash the access point

On the [Flash AP](https://mathiasbk.github.io/openESL/#ap) tab, follow the three steps: choose your AP, flash it (plug in each board when asked), then give it your WiFi and an API token over the same cable. **Keep a copy of the token**: every API request needs it, and it cannot be read back. The last step shows the AP's address and a button to its dashboard.

Details: [Flashing the AP](Flashing-the-access-point) and [WiFi and API token](WiFi-and-API-token).

## 2. Flash the tags

Put a tag in the jig and flash it on the [Flash tag](https://mathiasbk.github.io/openESL/#tag) tab. The page backs up the tag's original firmware first, then writes OpenESL. With "Keep going" on, it waits for the next tag after each one.

When a flashed tag gets its battery back, it shows its start screen with its MAC and firmware version, finds the AP and starts polling it about once a minute.

Details: [Flashing tags](Flashing-tags).

No jig? A SoluM 1.54" or 2.9" on its original firmware can be used without flashing, with an AP built for it: [Tags without flashing](Tags-without-flashing) (experimental).

## 3. Pick or design a layout

The AP comes with the layouts `price` and `text`. To make your own, draw it on the [Design](https://mathiasbk.github.io/openESL/#design) tab and press **Send to your AP…**: choose **USB cable** if the AP is plugged into your computer, or **WiFi** to open the AP's own page and save it there.

Details: [Tag designer](Tag-designer), [Getting layouts onto the AP](Getting-layouts-onto-the-AP).

## 4. Send content

From any software that can make an HTTP request:

```bash
curl -X PUT http://openesl.local/api/tags/00000123456789A8 \
  -H "Authorization: Bearer $TOKEN" \
  -d '{"layout": "price", "fields": ["Lettmelk 1 L", "24,90", "kr 24,90/L"]}'
```

Put in the tag's MAC (on its start screen and on the dashboard), your API token, and your AP's name instead of `openesl.local` ([finding the AP](WiFi-and-API-token#finding-the-ap-on-the-network)). The tag shows the new content at its next poll, usually within a minute.

No command line? The AP's [Dashboard](Dashboard) can send text to a tag from the browser, and [Home Assistant](Home-Assistant) has an integration.

Details: [Sending content](Sending-content).

## 5. Keep an eye on it

Open `http://openesl-xxxx.local/dashboard`, with the four digits of its setup network ([finding the AP](WiFi-and-API-token#finding-the-ap-on-the-network)), to see every tag, what it shows, its battery and signal, and what needs attention.

Details: [Dashboard](Dashboard).

## No hardware yet?

[Open the demo](https://mathiasbk.github.io/openESL/?demo=browser#dashboard) on the web page: a pretend AP with six tags runs in your browser, so you can try the dashboard and the designer with nothing to install.

For the real firmware, the [simulator](https://github.com/mathiasbk/openESL/blob/master/sim/README.md) runs the tag firmware and the AP together on a PC, so you can try the API and the dashboard first. One command in a checkout of the repository starts an AP with six simulated tags and opens the dashboard connected to it:

```
python3 tools/demo.py            # Linux, macOS or WSL: needs make and a C compiler
python tools/demo.py --docker    # Windows: needs Docker Desktop
```
