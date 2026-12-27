// The crash-report mailbox: one request, one .zip the OpenRAC: Commando launcher made
// (core/src/report_send.rs), checked here and kept in a private Blob store. It only takes files in:
// nothing here reads or lists a report back to whoever asks.

import { randomInt } from "node:crypto";
import { inflateRawSync } from "node:zlib";

/** The largest .zip taken, and the most its files may unpack to. */
export const MAX_ZIP = 1_000_000;
export const MAX_UNPACKED = 4_000_000;
/** Reports taken in a day (UTC), from everyone together. With one list and one put per report,
 *  a full month is 1240 of the 2000 writes and lists the Hobby plan includes (LEEME.md). */
export const DAY_LIMIT = 20;

export const NAMES = ["report.json", "note.txt", "summary.txt", "crash.txt", "session.log", "launcher.log"];

const TEXT_FIELDS = { format: 40, launcher: 40, mod: 40, game: 16, kind: 8 };
const OPTIONAL_FIELDS = { planet: 60, reason: 600 };
const NUMBER_FIELDS = ["v", "level", "when"];

class Refused extends Error {}
const need = (ok, what) => {
  if (!ok) throw new Refused(what);
};

/** The files of the .zip, unpacked: `Map name -> Buffer`. Throws unless it is exactly what the
 *  launcher writes: known names, each once, stored or deflated, nothing before, between or after. */
export function unzip(zip) {
  need(zip.length >= 22 && zip.readUInt32LE(0) === 0x04034b50, "not a zip");
  const end = zip.length - 22;
  need(zip.readUInt32LE(end) === 0x06054b50 && zip.readUInt16LE(end + 20) === 0, "bad zip end");
  const count = zip.readUInt16LE(end + 10);
  const centralSize = zip.readUInt32LE(end + 12);
  const central = zip.readUInt32LE(end + 16);
  need(count > 0 && count <= NAMES.length && central + centralSize === end, "bad zip directory");

  const files = new Map();
  let at = central;
  let next = 0; // where the next local entry must start
  let total = 0;
  for (let i = 0; i < count; i++) {
    need(at + 46 <= end && zip.readUInt32LE(at) === 0x02014b50, "bad zip directory");
    const flags = zip.readUInt16LE(at + 8);
    const method = zip.readUInt16LE(at + 10);
    const packed = zip.readUInt32LE(at + 20);
    const size = zip.readUInt32LE(at + 24);
    const nameLength = zip.readUInt16LE(at + 28);
    const offset = zip.readUInt32LE(at + 42);
    const name = zip.toString("latin1", at + 46, at + 46 + nameLength);
    need(NAMES.includes(name) && !files.has(name), "unexpected file in the zip");
    need((flags & 0x0009) === 0 && (method === 0 || method === 8), "unsupported zip entry");
    need(offset === next && offset + 30 <= central && zip.readUInt32LE(offset) === 0x04034b50, "bad zip entry");
    const localName = zip.readUInt16LE(offset + 26);
    const data = offset + 30 + localName + zip.readUInt16LE(offset + 28);
    need(zip.toString("latin1", offset + 30, offset + 30 + localName) === name, "bad zip entry name");
    need(data + packed <= central, "bad zip entry size");
    total += size;
    need(total <= MAX_UNPACKED, "unpacks to too much");

    const raw = zip.subarray(data, data + packed);
    let bytes = raw;
    if (method === 8) {
      try {
        bytes = inflateRawSync(raw, { maxOutputLength: size || 1 });
      } catch {
        throw new Refused("bad zip data");
      }
    }
    need(bytes.length === size, "bad zip entry size");
    files.set(name, bytes);
    next = data + packed;
    at += 46 + nameLength + zip.readUInt16LE(at + 30) + zip.readUInt16LE(at + 32);
  }
  need(next === central && at === end, "extra data in the zip");
  return files;
}

/** Checks the shape of a report's .zip; returns its files. */
export function check(zip) {
  const files = unzip(zip);
  need(files.has("report.json") && files.has("summary.txt"), "not a report");
  need(files.has("crash.txt") || files.has("session.log"), "not a report");

  let head;
  try {
    head = JSON.parse(files.get("report.json").toString("utf8"));
  } catch {
    throw new Refused("not a report");
  }
  need(head !== null && typeof head === "object" && !Array.isArray(head), "not a report");
  for (const key of Object.keys(head)) {
    need(key in TEXT_FIELDS || key in OPTIONAL_FIELDS || NUMBER_FIELDS.includes(key), "unknown field");
  }
  const text = (key, max) => typeof head[key] === "string" && head[key].length <= max;
  for (const [key, max] of Object.entries(TEXT_FIELDS)) need(text(key, max), `bad field ${key}`);
  for (const [key, max] of Object.entries(OPTIONAL_FIELDS)) {
    need(head[key] == null || text(key, max), `bad field ${key}`);
  }
  for (const key of NUMBER_FIELDS) need(head[key] == null || Number.isSafeInteger(head[key]), `bad field ${key}`);
  need(head.format === "openrac-commando-report" && head.v === 1, "not a report");
  need(head.kind === "crash" || head.kind === "session", "bad field kind");
  return files;
}

/** "ABCD-1234": no I or O, so that it can be read out. */
function newCode() {
  const letters = "ABCDEFGHJKLMNPQRSTUVWXYZ";
  let code = "";
  for (let i = 0; i < 4; i++) code += letters[randomInt(letters.length)];
  return `${code}-${String(randomInt(10_000)).padStart(4, "0")}`;
}

const answer = (status, body, headers = {}) => Response.json(body, { status, headers });

/** The request's body, or null as soon as it passes MAX_ZIP (whatever its header claimed). */
async function body(request) {
  const chunks = [];
  let size = 0;
  for await (const chunk of request.body ?? []) {
    size += chunk.length;
    if (size > MAX_ZIP) return null;
    chunks.push(chunk);
  }
  return Buffer.concat(chunks);
}

/** `POST /api/report`. `store.count(prefix, limit)`: files already there; `store.put(name, bytes)`. */
export function makeHandler(store, now = () => new Date()) {
  let fullDay = null; // this instance saw the day full: no more lists for it

  return async function handle(request) {
    if (request.method !== "POST") return answer(405, { error: "method" }, { Allow: "POST" });
    // The name of the file is this function's alone: a request that tries to give one is refused.
    if (new URL(request.url).search !== "" || request.headers.has("content-disposition")) {
      return answer(400, { error: "name" });
    }
    if (request.headers.get("content-type") !== "application/zip") return answer(415, { error: "type" });
    if (Number(request.headers.get("content-length") ?? 0) > MAX_ZIP) return answer(413, { error: "size" });
    const zip = await body(request);
    if (zip === null) return answer(413, { error: "size" });
    try {
      check(zip);
    } catch (e) {
      // A field or a length that does not fit can throw from Buffer too: all of it is a bad file.
      return answer(400, { error: "shape", why: e instanceof Refused ? e.message : "bad zip" });
    }

    const day = now().toISOString().slice(0, 10);
    try {
      if (fullDay === day || (await store.count(`${day}/`, DAY_LIMIT)) >= DAY_LIMIT) {
        fullDay = day;
        return answer(429, { error: "full" });
      }
      const code = newCode();
      await store.put(`${day}/${code}.zip`, zip);
      return answer(200, { code });
    } catch (e) {
      console.error("the store failed:", e?.message);
      return answer(503, { error: "store" });
    }
  };
}
