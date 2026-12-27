import { describe, expect, it } from "vitest";

import { parseInline, parseMarkdown, safeHref, splitNotes } from "./markdown";
import {
  afterUpdate,
  englishOnly,
  fetchReleases,
  fromBundled,
  fromGitHub,
  mergeNotes,
  notesBetween,
  noteState,
  readKept,
  type ReleaseNote,
} from "./releaseNotes";

const note = (version: string, extra: Partial<ReleaseNote> = {}): ReleaseNote => ({
  version,
  name: `OpenRAC: Commando ${version}`,
  date: null,
  body: `notes of ${version}`,
  prerelease: version.includes("-"),
  published: true,
  url: null,
  ...extra,
});

describe("markdown", () => {
  it("never makes HTML: a script tag is text", () => {
    const blocks = parseMarkdown("<script>alert(1)</script>\n\n**<img src=x onerror=alert(1)>**");

    expect(blocks[0]).toEqual({
      t: "p",
      children: [{ t: "text", text: "<script>alert(1)</script>" }],
    });
    expect(blocks[1]).toEqual({
      t: "p",
      children: [{ t: "b", children: [{ t: "text", text: "<img src=x onerror=alert(1)>" }] }],
    });
  });

  it("opens only http(s) links", () => {
    expect(safeHref("javascript:alert(1)")).toBeNull();
    expect(safeHref("../../releases/latest")).toBeNull();
    expect(safeHref("data:text/html,x")).toBeNull();
    expect(safeHref("https://github.com/a/b")).toBe("https://github.com/a/b");
    expect(parseInline("[x](javascript:alert(1))")[0]).toMatchObject({ t: "link", href: null });
  });

  it("reads the marks the notes use", () => {
    expect(parseInline("**More info** → *Run* `SCUS-97268`")).toEqual([
      { t: "b", children: [{ t: "text", text: "More info" }] },
      { t: "text", text: " → " },
      { t: "i", children: [{ t: "text", text: "Run" }] },
      { t: "text", text: " " },
      { t: "code", text: "SCUS-97268" },
    ]);
    expect(parseInline("snake_case_name")).toEqual([{ t: "text", text: "snake_case_name" }]);
  });

  it("keeps a list item's indented lines in it", () => {
    const blocks = parseMarkdown(
      "1. Download it.\n   If Windows asks: **Run anyway**.\n2. Open it.",
    );

    expect(blocks).toHaveLength(1);
    expect(blocks[0]).toMatchObject({ t: "ol" });
    const list = blocks[0] as { items: unknown[][] };

    expect(list.items).toHaveLength(2);
    expect(list.items[0]).toContainEqual({ t: "br" });
  });

  it("shows what changed and folds the download page's text", () => {
    const text = [
      "If you already have it, update in Settings.",
      "## New in this build (Commando Protocol 0.2.5)",
      "- Weapon balance fixed.",
      "## Install (first time)",
      "1. Download it.",
      "## Known issues",
      "- Expect bugs.",
    ].join("\n");
    const { main, rest } = splitNotes(parseMarkdown(text));

    expect(main.map((s) => s.title)).toEqual([
      "New in this build (Commando Protocol 0.2.5)",
      "Known issues",
    ]);
    expect(rest.map((s) => s.title)).toEqual(["", "Install (first time)"]);
  });
});

describe("release notes", () => {
  it("reads GitHub's releases, drafts left out", () => {
    const list = fromGitHub([
      {
        tag_name: "v0.2.3",
        name: "OpenRAC: Commando 0.2.3",
        body: "x",
        published_at: "2026-11-28T16:50:11Z",
      },
      { tag_name: "v0.2.4", draft: true },
      { tag_name: "v0.1.0-beta", prerelease: true, body: "b" },
    ]);

    expect(list.map((n) => n.version)).toEqual(["0.2.3", "0.1.0-beta"]);
    expect(list[1]?.prerelease).toBe(true);
  });

  it("reads the installer's copy, its English notes only", () => {
    const list = fromBundled({
      "../assets/commando-notes/release-v0.2.4.md": "en",
      "../assets/commando-notes/release-v0.2.4.es.md": "es",
      "../assets/commando-notes/README.md": "no",
      "../assets/commando-notes/release-v0.1.0-beta.md": "beta",
    });

    expect(list).toHaveLength(2);
    expect(list.find((n) => n.version === "0.2.4")?.body).toBe("en");
    expect(list.find((n) => n.version === "0.1.0-beta")?.prerelease).toBe(true);
  });

  it("merges by version, newest first, GitHub over the copy", () => {
    const bundled = [note("0.2.4", { published: false }), note("0.2.3", { published: false })];
    const github = [
      note("0.2.3", { body: "from GitHub", date: "2026-11-28T16:50:11Z" }),
      note("0.1.0-beta"),
      note("0.2.0-beta"),
      note("0.2.0"),
    ];
    const merged = mergeNotes(bundled, github);

    expect(merged.map((n) => n.version)).toEqual([
      "0.2.4",
      "0.2.3",
      "0.2.0",
      "0.2.0-beta",
      "0.1.0-beta",
    ]);
    expect(merged[1]).toMatchObject({
      body: "from GitHub",
      published: true,
      date: "2026-11-28T16:50:11Z",
    });
  });

  it("marks the installed version and the updates on offer", () => {
    expect(noteState(note("0.2.4"), "0.2.4")).toBe("installed");
    expect(noteState(note("0.2.5"), "0.2.4")).toBe("available");
    expect(noteState(note("0.2.5", { published: false }), "0.2.4")).toBe("newer");
    expect(noteState(note("0.3.0-beta"), "0.2.4")).toBe("newer");
    expect(noteState(note("0.2.3"), "0.2.4")).toBe("older");
    expect(noteState(note("0.2.0-beta"), "0.2.0")).toBe("older");
  });

  it("picks the versions between two", () => {
    const list = mergeNotes(["0.2.4", "0.2.3", "0.2.2", "0.2.1"].map((v) => note(v)));

    expect(notesBetween(list, "0.2.1", "0.2.4").map((n) => n.version)).toEqual([
      "0.2.4",
      "0.2.3",
      "0.2.2",
    ]);
    expect(notesBetween(list, null, "0.2.3").map((n) => n.version)).toEqual(["0.2.3"]);
  });

  it("shows the notes once after an update, never on a first install", () => {
    expect(afterUpdate("0.2.3", "0.2.4", true)).toEqual({ since: "0.2.3" });
    expect(afterUpdate("0.2.4", "0.2.4", true)).toBeNull();
    expect(afterUpdate("0.2.5", "0.2.4", true)).toBeNull();
    expect(afterUpdate(null, "0.2.4", true)).toEqual({ since: null });
    expect(afterUpdate(null, "0.2.4", false)).toBeNull();
  });

  it("drops the Spanish copy a release's page carries", () => {
    const body =
      "## New in this build\r\n- Fixed.\r\n\r\n---\r\n\r\n# En español\r\n\r\n## Novedades\r\n- Arreglado.";

    expect(englishOnly(body).trim()).toBe("## New in this build\r\n- Fixed.");
    expect(mergeNotes([note("0.2.10", { body })])[0]?.body).not.toContain("Arreglado");
    expect(englishOnly("## New\n- En español too.")).toBe("## New\n- En español too.");
  });

  it("reads a kept copy, and nothing from a broken one", () => {
    const store = (v: string | null) => ({ getItem: () => v });

    expect(readKept(store("{bad"))).toBeNull();
    expect(readKept(store(null))).toBeNull();
    expect(
      readKept(store(JSON.stringify({ fetchedAt: 5, notes: [note("0.2.3"), { x: 1 }] }))),
    ).toMatchObject({
      fetchedAt: 5,
      notes: [{ version: "0.2.3" }],
    });
  });

  it("asks GitHub without credentials, and says why it failed", async () => {
    let asked: RequestInit | undefined;
    const ok = ((_url: string, init?: RequestInit) => {
      asked = init;

      return Promise.resolve(
        new Response(JSON.stringify([{ tag_name: "v0.2.3", body: "x" }]), { status: 200 }),
      );
    }) as typeof fetch;

    expect((await fetchReleases("a/b", ok)).map((n) => n.version)).toEqual(["0.2.3"]);
    expect(asked?.credentials).toBe("omit");
    expect(asked?.referrerPolicy).toBe("no-referrer");

    const down = (() => Promise.reject(new TypeError("network"))) as typeof fetch;
    const limited = (() => Promise.resolve(new Response("", { status: 403 }))) as typeof fetch;

    await expect(fetchReleases("a/b", down)).rejects.toThrow("offline");
    await expect(fetchReleases("a/b", limited)).rejects.toThrow("limit");
  });
});
