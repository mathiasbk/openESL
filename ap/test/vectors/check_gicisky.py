#!/usr/bin/env python3
"""Checks shared/test-vectors/gicisky-29-bwry.json the way another implementation reads it
(README.md here), with the standard library only:

  python3 ap/test/vectors/check_gicisky.py [FILE]

- every input is made again from its description and has the SHA-256 the file gives;
- every framebuffer has the size and the SHA-256 the file gives;
- the transfer's chunks carry their index and, put together, are the framebuffer.

It does not pack: the packing is checked against esl_gicisky.c by `make` in ap/test, which
writes the file again and compares.
"""
import base64
import hashlib
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT = os.path.normpath(os.path.join(HERE, "..", "..", "..", "shared", "test-vectors", "gicisky-29-bwry.json"))


def lcg(seed, n):
    """x = x * 1103515245 + 12345 (mod 2^32); each byte is bits 16-23 of the new x."""
    out = bytearray(n)
    x = seed
    for i in range(n):
        x = (x * 1103515245 + 12345) & 0xFFFFFFFF
        out[i] = (x >> 16) & 0xFF
    return bytes(out)


def plane(spec, width, col_bytes):
    size = width * col_bytes
    if "fill" in spec:
        return bytes([spec["fill"]]) * size
    if "lcg" in spec:
        return lcg(spec["lcg"], size)
    x0, y0, w, h = spec["rect"]
    buf = bytearray(size)
    for x in range(x0, x0 + w):
        for y in range(y0, y0 + h):
            buf[x * col_bytes + (y >> 3)] |= 1 << (7 - (y & 7))
    return bytes(buf)


def logical(spec, width, height):
    size = width * height // 4
    if "lcg" in spec:
        return lcg(spec["lcg"], size)
    tl, tr, bl, br = spec["quadrants"]
    buf = bytearray(size)
    for y in range(height):
        for x in range(width):
            if x < width // 2:
                v = tl if y < height // 2 else bl
            else:
                v = tr if y < height // 2 else br
            i = y * width + x
            buf[i >> 2] |= v << (6 - 2 * (i & 3))
    return bytes(buf)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def check(path):
    with open(path, encoding="utf-8") as f:
        v = json.load(f)
    w, h, cb, size = v["width"], v["height"], v["col_bytes"], v["fb_size"]
    problems = []

    def expect(ok, what):
        if not ok:
            problems.append(what)

    for c in v["pack_planes"]:
        data = b"".join(plane(s, w, cb) for s in c["planes"])
        expect(sha(data) == c["input_sha256"], f"pack_planes {c['name']}: input SHA-256")
        fb = base64.b64decode(c["fb"])
        expect(len(fb) == size, f"pack_planes {c['name']}: framebuffer size {len(fb)}")
        expect(sha(fb) == c["fb_sha256"], f"pack_planes {c['name']}: framebuffer SHA-256")
    for c in v["pack_logical_2bpp"]:
        data = logical(c["logical"], w, h)
        expect(sha(data) == c["input_sha256"], f"pack_logical_2bpp {c['name']}: input SHA-256")
        fb = base64.b64decode(c["fb"])
        expect(len(fb) == size, f"pack_logical_2bpp {c['name']}: framebuffer size {len(fb)}")
        expect(sha(fb) == c["fb_sha256"], f"pack_logical_2bpp {c['name']}: framebuffer SHA-256")

    send = v["send"]
    fb = lcg(send["fb"]["lcg"], size)
    expect(sha(fb) == send["fb_sha256"], "send: framebuffer SHA-256")
    chunks = [bytes.fromhex(s["data"]) for s in send["steps"] if s.get("write") == "FEF2"]
    expect(len(chunks) == v["chunks"], f"send: {len(chunks)} chunks")
    for i, c in enumerate(chunks):
        expect(int.from_bytes(c[:4], "little") == i, f"send: chunk {i} index")
        expect(len(c) - 4 <= v["chunk"], f"send: chunk {i} size {len(c) - 4}")
    expect(b"".join(c[4:] for c in chunks) == fb, "send: the chunks are not the framebuffer")
    kinds = ["write" if "write" in s else "wait" for s in send["steps"]]
    expect(all(a != b for a, b in zip(kinds, kinds[1:])) and kinds[:1] == ["write"],
           "send: writes and waits do not take turns")
    return problems


def main(argv):
    path = argv[1] if len(argv) > 1 else DEFAULT
    problems = check(path)
    for p in problems:
        print(f"{os.path.basename(path)}: {p}", file=sys.stderr)
    if problems:
        return 1
    print(f"{os.path.basename(path)}: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
