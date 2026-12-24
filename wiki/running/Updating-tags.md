# Updating tags

Tags get new firmware over the radio, through the AP. The AP holds one image per tag model and hands it to the tags of that model, block by block, when they poll. No jig needed.

## One first, then the rest

Give new firmware to **one tag of each model first**:

1. On the [Dashboard](Dashboard), tick one tag and send it the firmware (or `PUT /api/tag-firmware?to=<MAC>`).
2. Watch it until it has installed and checked in for at least 10 polls. Its start screen shows the new version, and the Firmware page of the dashboard says "Tried: runs on 1 tag" with the polls so far, then "safe for the rest" once it has polled 10 times without problems.
3. Give it to the rest of that model: `POST /api/tag-firmware/{model}?to=all`, or tick them on the dashboard.

The dashboard helps with this: when firmware is about to go to several tags of a model and no tag has polled 10 times on that version without problems, it asks first, with **Send to one first** as the default. That picks one of the tags (no problems, best signal) and sends the firmware to it alone. It asks again before more tags get a version that tags have had problems with in their first 30 polls on it (drawing failed, silent, content cannot be shown, or the tag rejected the image), and counts a tag that went silent right after it installed the new firmware against that firmware. Sending a firmware file to all tags of a model always asks. The dashboard counts the polls it sees itself, in that browser, from the first time it sees a tag on the version, so a browser that was not open during the update counts from when it is opened.

A tag running older firmware than the web page has gets a small arrow in its firmware column on the dashboard.

## From the terminal

```sh
python3 esl_client.py tag-ota openesl-tag-1.54-<version>-ota.bin --to <MAC>   # one tag first
python3 esl_client.py tag-ota                      # each model: which image, for whom, how many tags have it
python3 esl_client.py tag-ota --to <MAC>,<MAC>     # a few more tags
python3 esl_client.py tag-ota --model 1.54 --all   # every 1.54 tag, once the first one runs it
```

`tag-ota <file>` sends nothing unless you say who gets it: `--to` with one or more MACs (at most 64; 16 on an AP before 1.0.0), or `--all` for every tag of that model at once. `--model ... --all` without a file is refused while no tag runs the new version yet. `tag-ota --delete MODEL` stops the updates.

## Good to know

- A release that does not change a model's firmware keeps the same version for it, so nothing is sent.
- An update costs some battery: the tag downloads about 40 KB.
- A tag fetches about 11 KB per wake-up, and between the parts it comes back after a few seconds instead of after its poll interval, so an update takes a few minutes whatever the interval is. Many tags at once keep the radio busy for longer, and the dashboard can feel slower meanwhile on an ESP32-C6 AP.
- To go back, upload the older release's tag firmware the same way. A tag takes any version that is not its own.
- A tag that does not start after an update has to go back in the jig ([Flashing tags](Flashing-tags)).
- Tags flashed before 0.3.0 have no bootloader and need one pass in the jig first.

How it works inside: [docs/tag-ota.md](https://github.com/mathiasbk/openESL/blob/master/docs/tag-ota.md).
