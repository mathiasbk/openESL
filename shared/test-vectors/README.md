# Test vectors

Bytes that two implementations of the same thing must agree on. Each file is read by the tests of
every implementation, so a change on one side that the other does not have fails a test.

| File | Who reads it | Kept how |
|------|--------------|----------|
| `gicisky-29-bwry.json` | the AP (`esl_gicisky.c`), and anything else that drives the Gicisky Bluetooth tag | written by `make -C ap/test vectors`, never by hand: [ap/test/vectors/README.md](../../ap/test/vectors/README.md) |
| `zbs-flasher.json` | `tools/flash-tui` (`tests/test_vectors.py`) and the web page's Flash tag (`web/test/tagflash_vectors.test.mjs`) | by hand, below |
| `ap-serial.json` | `SerialClient` in `tools/esl-client` (`SerialVectorTest` in `test_esl_client.py`) and the web page's USB connection to an AP (`web/test/apserial_vectors.test.mjs`) | by hand, below |

## Changing a hand-kept file

The two flashers and the two USB clients are ports of each other (the table in
[web/README.md](../../web/README.md)). When one of them should behave differently, change the
vector, both implementations and both tests in the same pull request. A change to the flasher
vectors means a change to what happens to a tag in the jig: say so in the pull request.

Bytes are lowercase hex strings. Addresses in `set` are hex strings (`"0xFC06"`).

## `zbs-flasher.json`

The [ZBS_Flasher](https://github.com/atc1441/ZBS_Flasher) protocol and the per-tag job
(`tools/flash-tui/zbs_proto.py` describes the frames, `workflow.py` the job).

- **`frames`:** `cmd` and `data` and the whole frame the client sends (`AT`, cmd, length, data, CRC).
- **`exchanges`:** one client call (`call.op` is the Python method name: `version`, `begin`,
  `select_page`, `read_chunk`, `read`, `write_chunk`, `write`, `erase_main`, `reset`) against a
  scripted flasher. Each step is a frame the client must send (`host`) and the bytes the flasher
  answers with (`flasher`; empty is no answer, which the client sees as a timeout). The client
  makes `retries` tries. The call returns `result` (hex for reads, `null` for no value), or fails
  with `error.type`: `FlasherError`, `NoTagError`, or `range` for arguments refused before
  anything is sent (`ValueError` in Python, `RangeError` in JavaScript). `error.message`, if
  there, is part of the message, compared without case. Every step must be used.
- **`mac`:** the MAC and barcode helpers. A `model` is the registry's `build` (`"29"`, `"154"`).
- **`jobs`:** the whole job against each side's simulated flasher
  (`fake_flasher.py`, `web/test/fake_flasher.mjs`). The tag is described, not stored:
  - `flash` (64 KB) and `info` (1 KB): byte `i` is `(i * mul + add) & 0xFF` below `fill_to`,
    `0xFF` above it, then the `set` bytes. `tag: null` is an empty jig.
  - `firmware`: `size` bytes of `(i * mul + add) & 0xFF`, with `blank` (`[from, to)`) set to `0xFF`.
  - `backup`: a backup of the main flash already stored for `mac` before the job.
  - `manual_mac`, `write_mac`: as typed in, and `--no-mac-write`.

  `result` is what the job returns. `commands` lists the command bytes the flasher got, in order,
  with repeats counted (`[22, 516]` is 516 reads in a row). `after` is the tag when the job
  is done: the info page MAC bytes and SHA-256 of the main flash and the info page.

## `ap-serial.json`

The AP's API over its USB port (`ap/main/serial_api.c`):

```
host -> AP:  @ESL <seq> <METHOD> <uri> <len>\n<len bytes body>
AP -> host:  @ESL <seq> <status> <len>[+] <len bytes body>\n
```

Each case is one request on a new connection, so `seq` is 1. `host` is what the client must
write. `ap` is everything the AP sends after it (log lines included) and then nothing. The client
returns `result` (`status` and `body` as text), or `error: "no_answer"` when the reply does not
come or stops (`ConnectionError` in Python, `ApSerialError` with status 0 in JavaScript).
