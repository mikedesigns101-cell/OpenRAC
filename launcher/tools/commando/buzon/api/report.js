// Vercel Function: POST /api/report (../lib/buzon.js). The store is private: nothing in this
// project serves a report back.

import { list, put } from "@vercel/blob";

import { makeHandler } from "../lib/buzon.js";

const handle = makeHandler({
  count: async (prefix, limit) => (await list({ prefix, limit })).blobs.length,
  put: (name, bytes) =>
    put(name, bytes, { access: "private", addRandomSuffix: false, contentType: "application/zip" }),
});

export default { fetch: handle };
