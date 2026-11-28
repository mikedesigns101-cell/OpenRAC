// Simple Markdown for release notes (OpenRAC: Commando's "What's new"): headings, paragraphs, lists,
// bold, italics, code and links, read into a tree that Markdown.svelte draws with Svelte's own
// elements. Nothing in the text is ever HTML: a `<script>` is shown as the letters it is, and a link
// opens only when it is http(s). No Svelte or Tauri here, so it can be tested.

export type Inline =
  | { t: "text"; text: string }
  | { t: "br" }
  | { t: "code"; text: string }
  | { t: "b" | "i"; children: Inline[] }
  /** `href` is null for a link that is not http(s): its text is shown, nothing opens. */
  | { t: "link"; href: string | null; children: Inline[] };

export type Block =
  | { t: "h"; level: 1 | 2 | 3; children: Inline[] }
  | { t: "p"; children: Inline[] }
  | { t: "ul" | "ol"; items: Inline[][] }
  | { t: "hr" };

/** HREF when it is a web address (http or https), else null. */
export function safeHref(href: string): string | null {
  const text = href.trim();

  if (!/^https?:\/\//i.test(text)) return null;

  try {
    const url = new URL(text);

    return url.protocol === "https:" || url.protocol === "http:" ? url.href : null;
  } catch {
    return null;
  }
}

/** The inline marks of one line (or of lines joined): `code`, **bold**, *italics*, [links](url). */
export function parseInline(text: string): Inline[] {
  const out: Inline[] = [];
  let plain = "";
  const flush = () => {
    if (plain) out.push({ t: "text", text: plain });
    plain = "";
  };
  let i = 0;

  while (i < text.length) {
    const c = text[i] ?? "";

    if (c === "\\" && i + 1 < text.length && /[\\`*_[\]()#\-!.]/.test(text[i + 1] ?? "")) {
      plain += text[i + 1] ?? "";
      i += 2;
      continue;
    }

    if (c === "\n") {
      flush();
      out.push({ t: "br" });
      i++;
      continue;
    }

    if (c === "`") {
      const end = text.indexOf("`", i + 1);

      if (end > i + 1) {
        flush();
        out.push({ t: "code", text: text.slice(i + 1, end) });
        i = end + 1;
        continue;
      }
    }

    if (text.startsWith("**", i) || text.startsWith("__", i)) {
      const mark = text.slice(i, i + 2);
      const end = text.indexOf(mark, i + 2);

      if (end > i + 2) {
        flush();
        out.push({ t: "b", children: parseInline(text.slice(i + 2, end)) });
        i = end + 2;
        continue;
      }
    }

    if ((c === "*" || c === "_") && text[i + 1] !== " ") {
      const end = text.indexOf(c, i + 1);
      // An underscore inside a word (snake_case) is a letter, not italics.
      const wordy = c === "_" && /\w/.test(text[i - 1] ?? "");

      if (end > i + 1 && !wordy && text[end - 1] !== " ") {
        flush();
        out.push({ t: "i", children: parseInline(text.slice(i + 1, end)) });
        i = end + 1;
        continue;
      }
    }

    if (c === "[") {
      const close = text.indexOf("](", i + 1);
      const end = close > i ? text.indexOf(")", close + 2) : -1;

      if (close > i && end > close) {
        flush();
        out.push({
          t: "link",
          href: safeHref(text.slice(close + 2, end)),
          children: parseInline(text.slice(i + 1, close)),
        });
        i = end + 1;
        continue;
      }
    }

    plain += c;
    i++;
  }

  flush();

  return out;
}

interface ListAcc {
  t: "ul" | "ol";
  items: string[][];
}

const HEADING = /^(#{1,6})\s+(.*?)\s*#*\s*$/;
const BULLET = /^\s{0,3}[-*+]\s+(.*)$/;
const NUMBERED = /^\s{0,3}\d{1,3}[.)]\s+(.*)$/;
const RULE = /^\s{0,3}([-*_])(\s*\1){2,}\s*$/;

/** TEXT read into blocks. A list item's indented lines below it are part of it, on lines of their own. */
export function parseMarkdown(text: string): Block[] {
  const lines = text.replace(/\r\n?/g, "\n").split("\n");
  const blocks: Block[] = [];
  let para: string[] = [];
  let list: ListAcc | null = null;
  // The list being read, as TypeScript cannot tell that endList() empties it.
  const openList = (): ListAcc | null => list;

  const endPara = () => {
    if (para.length) blocks.push({ t: "p", children: parseInline(para.join(" ")) });
    para = [];
  };
  const endList = () => {
    if (list) {
      blocks.push({ t: list.t, items: list.items.map((lines) => parseInline(lines.join("\n"))) });
    }

    list = null;
  };

  for (const raw of lines) {
    const line = raw.replace(/\s+$/, "");

    if (!line.trim()) {
      endPara();
      // A blank line inside a list keeps it going: its next item, or its item's indented lines.
      continue;
    }

    const heading = HEADING.exec(line);

    if (heading && !/^\s/.test(line)) {
      endPara();
      endList();
      const level = Math.min(3, heading[1]?.length ?? 1) as 1 | 2 | 3;

      blocks.push({ t: "h", level, children: parseInline(heading[2] ?? "") });
      continue;
    }

    if (RULE.test(line)) {
      endPara();
      endList();
      blocks.push({ t: "hr" });
      continue;
    }

    const bullet = BULLET.exec(line);
    const numbered = bullet ? null : NUMBERED.exec(line);

    if (bullet || numbered) {
      endPara();
      const kind = bullet ? "ul" : "ol";
      const current = openList();

      if (current?.t !== kind) {
        endList();
        list = { t: kind, items: [] };
      }

      list?.items.push([(bullet ?? numbered)?.[1] ?? ""]);
      continue;
    }

    // An indented line under a list item belongs to it.
    const open = openList();

    if (open && /^\s{2,}/.test(raw) && open.items.length) {
      open.items[open.items.length - 1]?.push(line.trim());
      continue;
    }

    endList();
    para.push(line.trim());
  }

  endPara();
  endList();

  return blocks;
}

/** A part of the notes under one `##` heading (the part before the first has no heading). */
export interface Section {
  heading: Inline[] | null;
  title: string;
  blocks: Block[];
}

/** The letters of INLINES, marks taken off. */
export function plainText(inlines: Inline[]): string {
  return inlines
    .map((n) =>
      n.t === "text" || n.t === "code" ? n.text : n.t === "br" ? " " : plainText(n.children),
    )
    .join("");
}

/** BLOCKS cut at their level-1 and level-2 headings. */
export function sections(blocks: Block[]): Section[] {
  const out: Section[] = [];
  let current: Section = { heading: null, title: "", blocks: [] };

  for (const b of blocks) {
    if (b.t === "h" && b.level <= 2) {
      if (current.heading || current.blocks.length) out.push(current);
      current = { heading: b.children, title: plainText(b.children), blocks: [] };
    } else {
      current.blocks.push(b);
    }
  }

  if (current.heading || current.blocks.length) out.push(current);

  return out;
}

/** The parts of a release's notes that say what changed: what is new, fixed or known. The rest (how to
 *  install, how to report a bug) is the download page's, folded away under "Full notes". */
const CHANGES =
  /new in|in this build|what'?s new|changes|changed|fixed|fixes|improve|known issues|novedades|cambios|arreglos|problemas conocidos/i;

/** NOTES split into what changed (shown) and the rest (folded). Notes without such a part are shown whole. */
export function splitNotes(blocks: Block[]): { main: Section[]; rest: Section[] } {
  const all = sections(blocks);
  const main = all.filter((s) => s.heading && CHANGES.test(s.title));

  if (!main.length) return { main: all, rest: [] };

  return { main, rest: all.filter((s) => !main.includes(s)) };
}
