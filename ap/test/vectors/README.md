# Protocol test vectors

Some tags keep their maker's firmware, and openESL speaks their protocol. The AP does it in C
(`ap/components/esl_core`). Other programs may speak the same protocol without an AP, for example
Home Assistant driving a Bluetooth tag in Python. These files hold what the AP's code sends, so
another implementation can check that it sends the same bytes.

| File | Written by | From |
|------|------------|------|
| [`shared/test-vectors/gicisky-29-bwry.json`](../../../shared/test-vectors/gicisky-29-bwry.json) | `gen_gicisky.c` | `esl_gicisky.c`: the packers and the transfer ([docs/gicisky-296-bwry.md](../../../docs/gicisky-296-bwry.md)) |

`make` in `ap/test` (and so CI) writes each file again and fails when it differs from the one in
the repository. After a change to the protocol code, run

```
make -C ap/test vectors
```

and commit the new file with the change. A file that changes means every other implementation
must change too: say so in the pull request.

`check_gicisky.py` reads the file with the Python standard library only, the way another
implementation would: it makes every input again from its description and checks the
checksums and the chunks.

## The Gicisky file

The numbers at the top are the tag's: `width` × `height` is the picture (296 × 128), `col_bytes`
the bytes per column in a plane (16), `fb_size` the framebuffer (9472 bytes), `chunk` the image
bytes per chunk (240), `chunks` the number of chunks (40).

### Inputs

An input is not stored. The file says how to make it, and gives its SHA-256 as `input_sha256`:

- **A plane** (`pack_planes`) is how the AP draws one colour: 296 columns of 16 bytes, column `x`
  at byte `x * 16`, pixel `y` in byte `y / 8`, bit `7 - y % 8` (the top pixel in the most
  significant bit). A set bit is ink. The planes are black, then red, then yellow, and are put
  one after another. A case with one plane is a black and white picture, with two a black,
  white and red one.
  - `{"fill": B}`: every byte is `B`.
  - `{"rect": [x, y, w, h]}`: the pixels `x` to `x + w - 1`, `y` to `y + h - 1` are set, the
    rest are not.
  - `{"lcg": S}`: pseudo-random bytes, see below.
- **A logical image** (`pack_logical_2bpp`) is 296 × 128 pixels row by row, 2 bits each, four
  pixels per byte, the first in the most significant bits; pixel `(x, y)` is number
  `y * 296 + x`. The values are 0 black, 1 white, 2 yellow, 3 red.
  - `{"quadrants": [a, b, c, d]}`: `a` where `x < 148` and `y < 64`, `b` where `x >= 148` and
    `y < 64`, `c` where `x < 148` and `y >= 64`, `d` in the rest.
  - `{"lcg": S}`: pseudo-random bytes.
- **`lcg`**: start with `x = S`; for each byte, `x = (x * 1103515245 + 12345) mod 2^32`, and the
  byte is `(x >> 16) & 0xff`.

### Outputs

- `fb`: the tag's framebuffer (base64) that the packer makes from the input, and `fb_sha256`.
- `send.steps`: one transfer of the framebuffer `send.fb`, in order. `{"write": "FEF1" or
  "FEF2", "data": hex}` is a write to that characteristic (with a response, as the AP does);
  `{"wait": "FEF1", "prefix": hex}` is waiting for a notification on FEF1 that starts with
  those bytes. The central disconnects after the last step; the tag then refreshes its screen.

  The steps start once the link is set up, which the file does not hold: the AP asks for an
  ATT MTU of at least 247 (a chunk write is 244 bytes), finds `FEF1` and `FEF2` by UUID and
  enables notifications on `FEF1`, then on `FEF2` when it has a CCCD, as the maker's app does
  (`ap/main/ble.c`, [docs/gicisky-296-bwry.md](../../../docs/gicisky-296-bwry.md)).
