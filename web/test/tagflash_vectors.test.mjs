// The shared test vectors (shared/test-vectors/zbs-flasher.json) against js/zbs.js and js/tagflash.js.
// tools/flash-tui/tests/test_vectors.py runs the same file against zbs_proto.py and workflow.py, so
// the two flashers cannot drift apart without one of them failing. What each section means:
// shared/test-vectors/README.md.
import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { createHash } from "node:crypto";
import * as zp from "../js/zbs.js";
import * as wf from "../js/tagflash.js";
import { MODELS as REGISTRY } from "../js/models.js";
import { FakeFlasherTransport, FakeTag, MemoryBackups } from "./fake_flasher.mjs";

const V = JSON.parse(readFileSync(new URL("../../shared/test-vectors/zbs-flasher.json", import.meta.url), "utf8"));

// The vectors name models by build ("29", "154", as flash-tui does); the page by registry key ("2.9")
const keyOf = (build) => Object.keys(REGISTRY).find((k) => REGISTRY[k].build === build);
const buildOf = (key) => (key ? REGISTRY[key].build : null);

const fromHex = (s) => Uint8Array.from(s.match(/../g) || [], (x) => parseInt(x, 16));
const toHex = (b) => Array.from(b, (x) => x.toString(16).padStart(2, "0")).join("");
const sha256 = (b) => createHash("sha256").update(b).digest("hex");

// The flasher answers from a script: each write must be the next step's "host" bytes, and makes
// that step's "flasher" bytes readable
class ScriptedTransport {
  constructor(steps) {
    this.steps = steps.slice();
    this.rx = [];
  }
  async write(data) {
    assert.ok(this.steps.length, `wrote ${toHex(data)} after the last step`);
    const step = this.steps.shift();
    assert.equal(toHex(data), step.host);
    this.rx.push(...fromHex(step.flasher));
  }
  async read(n) {
    return Uint8Array.from(this.rx.splice(0, n));
  }
  async flushInput() {
    this.rx = [];
  }
}

function makeBytes(spec, size) {
  const out = new Uint8Array(size).fill(0xff);
  const fillTo = typeof spec.fill_to === "string" ? parseInt(spec.fill_to, 16) : spec.fill_to || 0;
  for (let i = 0; i < fillTo; i++) out[i] = (i * spec.mul + spec.add) & 0xff;
  for (const [addr, value] of Object.entries(spec.set || {})) out.set(fromHex(value), parseInt(addr, 16));
  return out;
}

function makeFirmware(spec) {
  const d = Uint8Array.from({ length: spec.size }, (_, i) => (i * spec.mul + spec.add) & 0xff);
  if (spec.blank) d.fill(0xff, spec.blank[0], spec.blank[1]);
  return d;
}

function runLength(cmds) {
  const out = [];
  for (const c of cmds) {
    if (out.length && out.at(-1)[0] === c) out.at(-1)[1]++;
    else out.push([c, 1]);
  }
  return out;
}

test("frames", () => {
  for (const c of V.frames) assert.equal(toHex(zp.encodeFrame(c.cmd, fromHex(c.data))), c.frame, `cmd ${c.cmd}`);
});

async function call(fl, c) {
  switch (c.op) {
    case "version": return fl.version();
    case "begin": return fl.begin();
    case "reset": return fl.reset();
    case "select_page": return fl.selectPage(c.page);
    case "read_chunk": return toHex(await fl.readChunk(c.addr, c.length));
    case "read": return toHex(await fl.read(c.addr, c.length));
    case "write_chunk": return fl.writeChunk(c.addr, fromHex(c.data));
    case "write": return fl.write(c.addr, fromHex(c.data));
    case "erase_main": return fl.eraseMain();
    default: throw new Error("unknown op " + c.op);
  }
}

for (const c of V.exchanges) {
  test(`exchange: ${c.name}`, async () => {
    const t = new ScriptedTransport(c.steps);
    const fl = new zp.ZbsFlasher(t, { retries: c.retries, slowSpi: !!c.call.slow_spi, timeoutMs: 5 });
    if (!c.error) {
      assert.deepEqual((await call(fl, c.call)) ?? null, c.result);
    } else {
      const kind = { FlasherError: zp.FlasherError, NoTagError: zp.NoTagError, range: RangeError }[c.error.type];
      await assert.rejects(call(fl, c.call), (e) => {
        assert.ok(e instanceof kind, `${e.name}: ${e.message}`);
        if (c.error.type === "FlasherError") assert.ok(!(e instanceof zp.NoTagError));
        if (c.error.message) assert.ok(e.message.toLowerCase().includes(c.error.message.toLowerCase()), e.message);
        return true;
      });
    }
    assert.equal(t.steps.length, 0, "steps left over");
  });
}

test("MAC from the stock bytes", () => {
  for (const c of V.mac.from_stock) {
    const m = wf.macFromStock(fromHex(c.raw), keyOf(c.model));
    assert.equal(m ? wf.macStr(m) : null, c.mac, c.raw);
  }
});

test("MAC from the info page", () => {
  for (const c of V.mac.from_info) {
    const info = new Uint8Array(zp.INFO_SIZE).fill(0xff);
    info.set(fromHex(c.bytes_at_0x10), wf.INFO_MAC_ADDR);
    const m = wf.macFromInfo(info);
    assert.equal(m ? wf.macStr(m) : null, c.mac, c.bytes_at_0x10);
  }
});

test("barcode from the stock bytes", () => {
  for (const c of V.mac.barcode_from_stock) assert.equal(wf.barcodeFromStock(fromHex(c.raw)), c.barcode, c.raw);
});

test("MAC typed in", () => {
  for (const c of V.mac.from_entry) {
    if (c.error) {
      assert.throws(() => wf.macFromEntry(c.text, keyOf(c.model)), (e) => e.message.includes(c.error), c.text);
    } else {
      const r = wf.macFromEntry(c.text, keyOf(c.model));
      assert.deepEqual([wf.macStr(r.mac), r.barcode], [c.mac, c.barcode], c.text);
    }
  }
});

test("model of a MAC", () => {
  for (const c of V.mac.model_of_mac) assert.equal(buildOf(wf.modelOfMac(fromHex(c.mac))), c.model, c.mac);
});

for (const c of V.jobs) {
  test(`job: ${c.name}`, async () => {
    const backups = new MemoryBackups();
    if (c.backup) backups.m.set(c.backup.mac, { flash: makeBytes(c.backup.flash, zp.FLASH_SIZE), info: null, model: "", barcode: "" });
    const tag = c.tag && new FakeTag(makeBytes(c.tag.flash, zp.FLASH_SIZE), makeBytes(c.tag.info, zp.INFO_SIZE));
    const port = new FakeFlasherTransport(tag);
    const r = await wf.flashTag(new zp.ZbsFlasher(port, { timeoutMs: 5 }), keyOf(c.model), makeFirmware(c.firmware), backups,
      { writeMac: c.write_mac ?? true, manualMac: c.manual_mac || "" });
    const got = { ok: r.ok, step: r.step, mac: r.mac, mac_source: r.macSource, barcode: r.barcode, backup: r.backup };
    assert.deepEqual(got, c.result, r.message);
    assert.deepEqual(runLength(port.commands), c.commands);
    if (tag) {
      assert.equal(tag.eraseCount[1], 0, "the info page must never be erased");
      assert.equal(toHex(tag.info.subarray(0x10, 0x18)), c.after.info_0x10);
      assert.equal(sha256(tag.flash), c.after.flash_sha256);
      assert.equal(sha256(tag.info), c.after.info_sha256);
    }
  });
}
