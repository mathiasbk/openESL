# Flashing tags

Each tag is flashed once over its test pads, in the [jig](Flashing-jig). After that it takes new firmware over the air.

Bluetooth tags are the exception: they keep the maker's firmware and are not flashed. openESL speaks their Bluetooth protocol with a separate BLE AP build; see [the Gicisky 2.9" BWRY](Gicisky-2.9-BWRY).

## What you need

- The jig with a D1 mini running ZBS_Flasher, plugged in by USB. [Building the flasher](Building-the-flasher) shows how to build and wire it.
- Chrome, Edge or Firefox 151+ on a computer. On Windows, Firefox gets no answer from a D1 mini with a CH340 chip: use Chrome or Edge there.
- The tag with its battery taken out, so the test pads are free.

## From the web page

The [Flash tag](https://mathiasbk.github.io/openESL/#tag) tab is a guide in steps, like the one for the AP:

1. **Choose tag.** Pick the tag model from the photos. The firmware is the page's own, or a `.bin` file. A model marked **experimental** (the [2.9" red](SoluM-2.9-red-ST-GR29000)) has not been tried on a real tag: flash one and check it first.
2. **Connect flasher.** Press **Connect flasher** and pick the D1 mini's port.
3. **Flash.** Put the tag in the jig and press **Flash tag**. The page reads the tag's MAC, **backs up the whole original firmware** in the browser ([Tag backups](Tag-backups)), writes the MAC to the info page if needed, then writes OpenESL and reads it back to check it. Each tag gets a row with its MAC, barcode and result.
4. **Done.** How many were flashed, and a button to export the new backups. Keep them somewhere safe.

Take the tag out, put the battery back, and it shows its start screen with its MAC and firmware version.

With **Keep going** on, the page waits for the next tag after each one, so you can do a stack in a row.

## A tag with no MAC

If an earlier build wiped the tag's MAC, the page asks for the barcode on its sticker or its MAC, and flashes it again with it. To get a tag's MAC from its barcode number: `esl_client.py mac 020663461013`.

## From the terminal

[flash-tui](https://github.com/mathiasbk/openESL/blob/master/tools/flash-tui/README.md) does the same steps in a terminal, with auto-detect: it flashes as soon as a tag answers in the jig. It is meant for flashing many tags in a row; for a few tags, this page is enough. Both are tested against the same cases, so they do the same thing to a tag.

```sh
python tools/flash-tui/flash_tui.py
```

## After flashing

The tag looks for the AP and polls it about once a minute. It turns up on the [Dashboard](Dashboard) at its first poll. If it finds no AP it shows "No AP found" after two hours and tries again less often to save battery. A tag that already shows content keeps it, with a small crossed-out signal mark in the top right corner instead.

Tags flashed with very old firmware (before 0.3.0) have no bootloader for updates over the air and need one more pass in the jig.
