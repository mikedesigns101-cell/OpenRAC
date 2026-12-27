// node --test (no dependencies): what the mailbox takes and what it refuses.

import assert from "node:assert/strict";
import { readdirSync } from "node:fs";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { deflateRawSync } from "node:zlib";

import { DAY_LIMIT, makeHandler, MAX_ZIP } from "./lib/buzon.js";

/** A .zip of `[name, bytes]`, deflated. The handler does not read the CRC. */
function zipOf(files) {
  const locals = [];
  const central = [];
  let offset = 0;
  for (const [name, content] of files) {
    const data = Buffer.from(content);
    const packed = deflateRawSync(data);
    const n = Buffer.from(name);
    const local = Buffer.alloc(30);
    local.writeUInt32LE(0x04034b50, 0);
    local.writeUInt16LE(8, 8);
    local.writeUInt32LE(packed.length, 18);
    local.writeUInt32LE(data.length, 22);
    local.writeUInt16LE(n.length, 26);
    locals.push(local, n, packed);
    const entry = Buffer.alloc(46);
    entry.writeUInt32LE(0x02014b50, 0);
    entry.writeUInt16LE(8, 10);
    entry.writeUInt32LE(packed.length, 20);
    entry.writeUInt32LE(data.length, 24);
    entry.writeUInt16LE(n.length, 28);
    entry.writeUInt32LE(offset, 42);
    central.push(entry, n);
    offset += 30 + n.length + packed.length;
  }
  const dir = Buffer.concat(central);
  const end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0);
  end.writeUInt16LE(files.length, 8);
  end.writeUInt16LE(files.length, 10);
  end.writeUInt32LE(dir.length, 12);
  end.writeUInt32LE(offset, 16);
  return Buffer.concat([...locals, dir, end]);
}

const HEAD = {
  format: "openrac-commando-report",
  v: 1,
  kind: "crash",
  launcher: "0.3.1",
  mod: "0.3.1",
  game: "rac2",
  planet: "Oozla",
  level: 1,
  reason: "access",
  when: 1_798_000_000,
};
const report = (head = HEAD, more = []) => [
  ["report.json", JSON.stringify(head)],
  ["summary.txt", "what happened"],
  ["crash.txt", "==== crash ===="],
  ...more,
];

function mailbox(already = 0) {
  const kept = new Map();
  const store = {
    count: async (_prefix, limit) => Math.min(already + kept.size, limit),
    put: async (name, bytes) => void kept.set(name, bytes),
  };
  const handle = makeHandler(store, () => new Date("2026-12-27T10:00:00Z"));
  const send = async (body, { method = "POST", url = "/api/report", headers = {} } = {}) => {
    const init = { method, headers: { "content-type": "application/zip", ...headers } };
    if (method !== "GET" && method !== "HEAD") init.body = body;
    const answer = await handle(new Request(`https://mailbox.test${url}`, init));
    return { status: answer.status, ...(await answer.json()) };
  };
  return { kept, send };
}

test("takes a report, names it itself and answers with the code", async () => {
  const { kept, send } = mailbox();
  const zip = zipOf(report());
  const answer = await send(zip);
  assert.equal(answer.status, 200);
  assert.match(answer.code, /^[A-HJ-NP-Z]{4}-\d{4}$/);
  assert.deepEqual([...kept.keys()], [`2026-12-27/${answer.code}.zip`]);
  assert.ok(kept.values().next().value.equals(zip));
});

test("refuses any other method, and no method gives a report back", async () => {
  const { kept, send } = mailbox();
  for (const method of ["GET", "PUT", "DELETE", "PATCH", "OPTIONS"]) {
    assert.equal((await send(zipOf(report()), { method })).status, 405, method);
  }
  assert.equal(kept.size, 0);
  // The project's only function, and the only static file.
  const here = (p) => readdirSync(fileURLToPath(new URL(p, import.meta.url)));
  assert.deepEqual(here("./api"), ["report.js"]);
  assert.deepEqual(here("./public"), ["robots.txt"]);
});

test("refuses more than 1 MB, said or not", async () => {
  const { kept, send } = mailbox();
  assert.equal((await send(Buffer.alloc(MAX_ZIP + 1))).status, 413);
  assert.equal((await send(zipOf(report()), { headers: { "content-length": String(MAX_ZIP + 1) } })).status, 413);
  assert.equal(kept.size, 0);
});

test("refuses junk, the wrong type and a report without its header", async () => {
  const { kept, send } = mailbox();
  assert.equal((await send(Buffer.from("hello"))).status, 400);
  assert.equal((await send(Buffer.alloc(5000, 7))).status, 400);
  assert.equal((await send(Buffer.from("PK\x03\x04 but nothing else at all, no end"))).status, 400);
  assert.equal((await send(zipOf(report()), { headers: { "content-type": "text/plain" } })).status, 415);
  assert.equal((await send(zipOf([["summary.txt", "x"], ["crash.txt", "x"]]))).status, 400);
  assert.equal((await send(zipOf(report({ ...HEAD, format: "other" })))).status, 400);
  assert.equal((await send(zipOf(report({ ...HEAD, extra: 1 })))).status, 400);
  assert.equal((await send(zipOf(report({ ...HEAD, reason: "x".repeat(601) })))).status, 400);
  assert.equal((await send(zipOf(report({ ...HEAD, level: "1" })))).status, 400);
  assert.equal((await send(Buffer.concat([zipOf(report()), Buffer.from("tail")]))).status, 400);
  // Declares less than it unpacks to (a zip bomb's lie).
  const bomb = zipOf(report(HEAD, [["session.log", "a".repeat(100_000)]]));
  const entry = bomb.lastIndexOf(Buffer.from([0x50, 0x4b, 0x01, 0x02]));
  bomb.writeUInt32LE(10, entry + 24);
  assert.equal((await send(bomb)).status, 400);
  assert.equal((await send(zipOf(report(HEAD, [["session.log", "a".repeat(5_000_000)]])))).status, 400);
  assert.equal(kept.size, 0);
});

test("refuses a zip with .. or any name that is not a report's", async () => {
  const { kept, send } = mailbox();
  for (const name of ["../evil.txt", "..\\evil.txt", "crashes/crash.txt", "/etc/passwd", "evil.exe", "report.json"]) {
    assert.equal((await send(zipOf(report(HEAD, [[name, "x"]])))).status, 400, name);
  }
  assert.equal(kept.size, 0);
});

test("refuses a name put by the client", async () => {
  const { kept, send } = mailbox();
  assert.equal((await send(zipOf(report()), { url: "/api/report?name=../../x.zip" })).status, 400);
  assert.equal(
    (await send(zipOf(report()), { headers: { "content-disposition": 'attachment; filename="x.zip"' } })).status,
    400,
  );
  // A header some clients use for it is not read: the name is still the function's.
  assert.equal((await send(zipOf(report()), { headers: { "x-filename": "mine.zip" } })).status, 200);
  assert.ok(![...kept.keys()].some((k) => k.includes("mine")));
});

test("stops at the day's limit", async () => {
  const { kept, send } = mailbox(DAY_LIMIT - 1);
  assert.equal((await send(zipOf(report()))).status, 200);
  assert.equal((await send(zipOf(report()))).status, 429);
  assert.equal(kept.size, 1);
});

test("says so when the store fails", async () => {
  const handle = makeHandler({
    count: async () => {
      throw new Error("over the plan");
    },
    put: async () => {},
  });
  const request = new Request("https://mailbox.test/api/report", {
    method: "POST",
    headers: { "content-type": "application/zip" },
    body: zipOf(report()),
  });
  assert.equal((await handle(request)).status, 503);
});
