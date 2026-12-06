"""The shared test vectors (shared/test-vectors/zbs-flasher.json) against zbs_proto.py and workflow.py.

web/test/tagflash_vectors.test.mjs runs the same file against js/zbs.js and js/tagflash.js, so the
two flashers cannot drift apart without one of them failing. What each section means:
shared/test-vectors/README.md.
"""
import collections
import hashlib
import json
import os
import tempfile
import unittest

import helpers  # noqa: F401  (path + real-port guard)
import fake_flasher as ff
import workflow as wf
import zbs_proto as zp

VECTORS = os.path.join(wf.ROOT, "shared", "test-vectors", "zbs-flasher.json")

with open(VECTORS, encoding="utf-8") as f:
    V = json.load(f)


class ScriptedPort:
    """A port whose flasher answers from a script: each write must be the next step's "host"
    bytes, and makes that step's "flasher" bytes readable."""

    def __init__(self, steps, test):
        self.steps = collections.deque(steps)
        self.test = test
        self.rx = collections.deque()

    @property
    def in_waiting(self):
        return len(self.rx)

    def reset_input_buffer(self):
        self.rx.clear()

    def write(self, data):
        self.test.assertTrue(self.steps, "wrote %s after the last step" % bytes(data).hex())
        step = self.steps.popleft()
        self.test.assertEqual(bytes(data).hex(), step["host"])
        self.rx.extend(bytes.fromhex(step["flasher"]))
        return len(data)

    def read(self, n=1):
        out = bytearray()
        while self.rx and len(out) < n:
            out.append(self.rx.popleft())
        return bytes(out)

    def read_until(self, expected=b"\n", size=None):
        out = bytearray()
        while self.rx:
            out.append(self.rx.popleft())
            if out.endswith(expected):
                break
        return bytes(out)


def make_bytes(spec, size):
    """Flash or info page from its description: byte i = (i * mul + add) & 0xFF below fill_to,
    0xFF above, then the "set" bytes (hex) at their addresses."""
    out = bytearray(b"\xff" * size)
    fill_to = spec.get("fill_to", 0)
    if isinstance(fill_to, str):
        fill_to = int(fill_to, 16)
    for i in range(fill_to):
        out[i] = (i * spec["mul"] + spec["add"]) & 0xFF
    for addr, value in spec.get("set", {}).items():
        b = bytes.fromhex(value)
        a = int(addr, 16)
        out[a:a + len(b)] = b
    return bytes(out)


def make_firmware(spec):
    data = bytearray((i * spec["mul"] + spec["add"]) & 0xFF for i in range(spec["size"]))
    if "blank" in spec:
        lo, hi = spec["blank"]
        data[lo:hi] = b"\xff" * (hi - lo)
    return bytes(data)


def run_length(cmds):
    out = []
    for c in cmds:
        if out and out[-1][0] == c:
            out[-1][1] += 1
        else:
            out.append([c, 1])
    return out


class FrameVectors(unittest.TestCase):
    def test_frames(self):
        for c in V["frames"]:
            with self.subTest(cmd=c["cmd"], data=c["data"][:16]):
                self.assertEqual(zp.encode_frame(c["cmd"], bytes.fromhex(c["data"])).hex(), c["frame"])


class ExchangeVectors(unittest.TestCase):
    def call(self, fl, call):
        op = call["op"]
        if op == "version":
            return fl.version()
        if op == "begin":
            return fl.begin()
        if op == "reset":
            return fl.reset()
        if op == "select_page":
            return fl.select_page(call["page"])
        if op == "read_chunk":
            return fl.read_chunk(call["addr"], call["length"]).hex()
        if op == "read":
            return fl.read(call["addr"], call["length"]).hex()
        if op == "write_chunk":
            return fl.write_chunk(call["addr"], bytes.fromhex(call["data"]))
        if op == "write":
            return fl.write(call["addr"], bytes.fromhex(call["data"]))
        if op == "erase_main":
            return fl.erase_main()
        self.fail("unknown op %r" % op)

    def test_exchanges(self):
        for c in V["exchanges"]:
            with self.subTest(c["name"]):
                port = ScriptedPort(c["steps"], self)
                fl = zp.ZbsFlasher(port, retries=c["retries"], slow_spi=c["call"].get("slow_spi", False))
                err = c.get("error")
                if err is None:
                    self.assertEqual(self.call(fl, c["call"]), c["result"])
                else:
                    kind = {"FlasherError": zp.FlasherError, "NoTagError": zp.NoTagError,
                            "range": ValueError}[err["type"]]
                    with self.assertRaises(kind) as cm:
                        self.call(fl, c["call"])
                    if err["type"] == "FlasherError":
                        self.assertNotIsInstance(cm.exception, zp.NoTagError)
                    if "message" in err:
                        self.assertIn(err["message"].lower(), str(cm.exception).lower())
                self.assertEqual(len(port.steps), 0, "steps left over")


class MacVectors(unittest.TestCase):
    def test_from_stock(self):
        for c in V["mac"]["from_stock"]:
            with self.subTest(c):
                m = wf.mac_from_stock(bytes.fromhex(c["raw"]), c["model"])
                self.assertEqual(wf.mac_str(m) if m else None, c["mac"])

    def test_from_info(self):
        for c in V["mac"]["from_info"]:
            with self.subTest(c):
                info = bytearray(b"\xff" * zp.INFO_SIZE)
                info[wf.INFO_MAC_ADDR:wf.INFO_MAC_ADDR + 8] = bytes.fromhex(c["bytes_at_0x10"])
                m = wf.mac_from_info(bytes(info))
                self.assertEqual(wf.mac_str(m) if m else None, c["mac"])

    def test_barcode_from_stock(self):
        for c in V["mac"]["barcode_from_stock"]:
            with self.subTest(c):
                self.assertEqual(wf.barcode_from_stock(bytes.fromhex(c["raw"])), c["barcode"])

    def test_from_entry(self):
        for c in V["mac"]["from_entry"]:
            with self.subTest(c):
                if "error" in c:
                    with self.assertRaises(ValueError) as cm:
                        wf.mac_from_entry(c["text"], c["model"])
                    self.assertIn(c["error"], str(cm.exception))
                else:
                    mac, barcode = wf.mac_from_entry(c["text"], c["model"])
                    self.assertEqual((wf.mac_str(mac), barcode), (c["mac"], c["barcode"]))

    def test_model_of_mac(self):
        for c in V["mac"]["model_of_mac"]:
            with self.subTest(c):
                self.assertEqual(wf.model_of_mac(bytes.fromhex(c["mac"])), c["model"])


class JobVectors(unittest.TestCase):
    def test_jobs(self):
        for c in V["jobs"]:
            with self.subTest(c["name"]), tempfile.TemporaryDirectory() as d:
                backup_dir = os.path.join(d, "backup")
                fw_path = os.path.join(d, "fw.bin")
                with open(fw_path, "wb") as f:
                    f.write(make_firmware(c["firmware"]))
                if "backup" in c:
                    os.makedirs(backup_dir)
                    with open(os.path.join(backup_dir, c["backup"]["mac"] + ".bin"), "wb") as f:
                        f.write(make_bytes(c["backup"]["flash"], zp.FLASH_SIZE))
                tag = None
                if c["tag"] is not None:
                    tag = ff.FakeTag(make_bytes(c["tag"]["flash"], zp.FLASH_SIZE),
                                     make_bytes(c["tag"]["info"], zp.INFO_SIZE))
                port = ff.FakeFlasherPort(tag)
                r = wf.flash_tag(zp.ZbsFlasher(port), c["model"], fw_path, backup_dir=backup_dir,
                                 log=lambda *_: None, write_mac=c.get("write_mac", True),
                                 manual_mac=c.get("manual_mac"))
                got = {"ok": r.ok, "step": r.step, "mac": wf.mac_str(r.mac) if r.mac else None,
                       "mac_source": r.mac_source, "barcode": r.barcode, "backup": r.backup}
                self.assertEqual(got, c["result"], r.message)
                self.assertEqual(run_length(port.commands), c["commands"])
                if tag is not None:
                    self.assertEqual(tag.erase_count[1], 0, "the info page must never be erased")
                    after = c["after"]
                    self.assertEqual(bytes(tag.info[0x10:0x18]).hex(), after["info_0x10"])
                    self.assertEqual(hashlib.sha256(tag.flash).hexdigest(), after["flash_sha256"])
                    self.assertEqual(hashlib.sha256(tag.info).hexdigest(), after["info_sha256"])


if __name__ == "__main__":
    unittest.main()
