// The shared vectors in shared/test-vectors/ap-serial.json against js/apserial.js.
// tools/esl-client/test_esl_client.py (SerialVectorTest) runs the same file against SerialClient in
// esl_client.py, so the two clients of the AP's USB port cannot drift apart.
import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { SerialAp, ApSerialError } from "../js/apserial.js";

const V = JSON.parse(readFileSync(new URL("../../shared/test-vectors/ap-serial.json", import.meta.url), "utf8"));
const enc = new TextEncoder();
const dec = new TextDecoder();

// The request must be the case's "host" bytes; the AP then sends its "ap" bytes and nothing more
function scripted(c) {
  let rx = [];
  let wrote = new Uint8Array(0);
  return {
    get wrote() { return dec.decode(wrote); },
    async write(data) {
      const b = new Uint8Array(wrote.length + data.length);
      b.set(wrote);
      b.set(data, wrote.length);
      wrote = b;
      if (dec.decode(wrote) === c.host) rx.push(...enc.encode(c.ap));
    },
    async read(n) {
      return Uint8Array.from(rx.splice(0, n));
    },
    async flushInput() {
      rx = [];
    },
  };
}

for (const c of V.cases) {
  test(c.name, async () => {
    const t = scripted(c);
    const ap = new SerialAp(t, { timeoutMs: 50 });
    const { method, path, body } = c.request;
    if (c.error) {
      await assert.rejects(ap.send(method, path, body), (e) => e instanceof ApSerialError && e.status === 0);
    } else {
      const r = await ap.send(method, path, body);
      assert.deepEqual({ status: r.status, body: dec.decode(r.body) }, c.result);
    }
    assert.equal(t.wrote, c.host);
  });
}
