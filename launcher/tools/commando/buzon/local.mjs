// The mailbox on this computer, for tests: the same handler as the Vercel function, on 127.0.0.1,
// keeping the reports in a folder. Every connection and request is a line on its output.
//   node local.mjs <folder> [port] [--wait <seconds>] [--status <code>]

import { mkdirSync, readdirSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { dirname, join } from "node:path";
import { Readable } from "node:stream";

import { makeHandler } from "./lib/buzon.js";

const args = process.argv.slice(2);
const option = (name) => {
  const at = args.indexOf(name);
  return at < 0 ? 0 : Number(args.splice(at, 2)[1]);
};
const wait = option("--wait");
const status = option("--status");
const [folder, port = "8787"] = args;
if (!folder) throw new Error("which folder keeps the reports?");

const handle = makeHandler({
  count: async (prefix, limit) => {
    try {
      return Math.min(readdirSync(join(folder, prefix)).length, limit);
    } catch {
      return 0;
    }
  },
  put: async (name, bytes) => {
    mkdirSync(dirname(join(folder, name)), { recursive: true });
    writeFileSync(join(folder, name), bytes, { flag: "wx" });
  },
});

const server = createServer(async (req, res) => {
  console.log(`request ${req.method} ${req.url}`);
  const headers = new Headers(req.headers);
  const init = { method: req.method, headers };
  if (req.method !== "GET" && req.method !== "HEAD") Object.assign(init, { body: Readable.toWeb(req), duplex: "half" });
  if (wait) await new Promise((done) => setTimeout(done, wait * 1000));
  // Only /api/report exists, as on Vercel.
  let answer;
  if (new URL(req.url, "http://127.0.0.1").pathname !== "/api/report") answer = new Response("not found", { status: 404 });
  else if (status) answer = new Response("{}", { status });
  else answer = await handle(new Request(`http://127.0.0.1${req.url}`, init));
  const text = await answer.text();
  console.log(`answer ${answer.status} ${text}`);
  res.writeHead(answer.status, Object.fromEntries(answer.headers));
  res.end(text);
});
server.on("connection", () => console.log("connection"));
server.listen(Number(port), "127.0.0.1", () => console.log(`listening ${server.address().port}`));
