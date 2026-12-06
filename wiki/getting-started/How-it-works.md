# How it works

```mermaid
flowchart TB
    client["<b>Your software</b><br/>Home Assistant, a till system, esl-client, a script<br/>PUT /api/tags/MAC with a layout name and text fields"]
    layout["<b>Layout file per tag model</b><br/>made in the tag designer<br/>JSON → compiler; an error gives 422 and says where"]
    fonts["<b>Fonts</b><br/>6 bitmap fonts<br/>built into the AP firmware"]
    render["<b>esl_render on the access point</b><br/>the same C code as the designer's preview,<br/>the simulator and the tests<br/>image_id = CRC-32, so an unchanged screen is never sent again"]
    label["<b>Tag</b><br/>one image slot in SPI flash → e-paper panel<br/>shows the last image after a restart, even without the AP"]
    client -- "only data, no pixels<br/>HTTP with an API token, over WiFi or USB" --> render
    layout --> render
    fonts --> render
    render -- "802.15.4 radio, when the tag polls (every 60 s)<br/>1 bit per pixel, compressed, 92-byte blocks" --> label
```

1. **Your software sends data, not pixels.** One HTTP request per tag (or up to 50 at once) names a layout and gives the text fields. See [Sending content](Sending-content).
2. **The access point draws the screen.** It keeps the text per tag, and draws the tag's screen from the layout file for that model and the fonts built into its firmware. The drawing code is the same C code as the preview in the [Tag designer](Tag-designer), the simulator and the tests, so what you see in the browser is what the tag shows.
3. **The tag asks, the AP answers.** Every 60 seconds the tag wakes, asks "anything new?", and goes back to sleep. When its screen has changed, the AP sends the new image over the 802.15.4 radio in small blocks. The image is compressed column against column, the way a fax compresses a page, so a typical price tag is about 500 bytes: six radio blocks instead of 52.
4. **The tag shows it.** It stores the image in its SPI flash and draws it on the e-paper panel. After a restart it shows the last image again, even without the AP.

An image that has not changed is never sent again, and a tag only redraws when its screen really changed. That is what keeps the batteries going. What happens when the AP restarts, goes away or changes channel: [Why tags stay connected](Why-tags-stay-connected).

The design in more depth: [docs/README.md](https://github.com/mathiasbk/openESL/blob/master/docs/README.md#the-main-choices-short-version) and [docs/architecture.md](https://github.com/mathiasbk/openESL/blob/master/docs/architecture.md).
