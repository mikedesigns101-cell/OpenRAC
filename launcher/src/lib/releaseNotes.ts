// OpenRAC: Commando's patch notes ("What's new"): every release of the launcher, newest first, from three
// places merged by version:
// - GitHub's public releases of COMMANDO_REPO (one request, no token, nothing about the player sent);
// - the copy of the last answer kept in this computer's storage, to read them offline;
// - the notes the installer carries (src/assets/commando-notes/release-v*.md, copied from the mod
//   project's beta/github/ by tools/commando/copiar_notas.py when a release is built), so a launcher
//   that never reached GitHub still has its own version's notes and every one before it.
// No Svelte or Tauri here, so it can be tested.

import { isNewerVersion } from "./updates";

/** Where OpenRAC: Commando is released (and updates from). */
export const COMMANDO_REPO = "mikedesigns101-cell/OpenRAC-Commando";

export interface ReleaseNote {
  /** `0.2.4`, `0.2.0-beta`: the tag without its `v`. */
  version: string;
  /** The release's title on GitHub, else `OpenRAC: Commando <version>`. */
  name: string;
  /** When it was published (ISO); null when only the installer's copy knows it. */
  date: string | null;
  /** Its notes, in Markdown: English, the app's language (englishOnly). */
  body: string;
  /** A pre-release on GitHub (the first test builds): the updater never offers those. */
  prerelease: boolean;
  /** Published on GitHub (seen there, or kept from there). */
  published: boolean;
  /** Its page on GitHub. */
  url: string | null;
}

export interface GitHubRelease {
  tag_name?: string;
  name?: string | null;
  body?: string | null;
  published_at?: string | null;
  html_url?: string;
  draft?: boolean;
  prerelease?: boolean;
}

/** TAG's version: `v0.2.4` -> `0.2.4`. */
export function versionOfTag(tag: string): string {
  return tag.trim().replace(/^[^0-9]*/, "");
}

/** GitHub's answer as notes (drafts left out). */
export function fromGitHub(list: GitHubRelease[]): ReleaseNote[] {
  return list.flatMap((r) => {
    const version = versionOfTag(r.tag_name ?? "");

    if (r.draft || !version) return [];

    return [
      {
        version,
        name: r.name?.trim() ? r.name.trim() : `OpenRAC: Commando ${version}`,
        date: r.published_at ?? null,
        body: r.body ?? "",
        prerelease: !!r.prerelease,
        published: true,
        url: r.html_url ?? null,
      },
    ];
  });
}

const BUNDLED_NAME = /release-v([0-9][\w.-]*?)\.md$/;

/** The installer's copy (file path -> its text, as Vite's import.meta.glob gives it) as notes: the
 *  English ones (release-v<version>.es.md is the download page's Spanish text, not the app's). */
export function fromBundled(files: Record<string, string>): ReleaseNote[] {
  return Object.entries(files).flatMap(([path, text]) => {
    const version = BUNDLED_NAME.exec(path.replace(/\\/g, "/"))?.[1];

    if (!version || version.endsWith(".es") || !text) return [];

    return [
      {
        version,
        name: `OpenRAC: Commando ${version}`,
        date: null,
        body: text,
        prerelease: version.includes("-"),
        published: false,
        url: null,
      },
    ];
  });
}

/** BODY without its Spanish copy: some releases' pages (0.2.10, 0.2.11) carry one after their English
 *  text, under "# En español", and the app is in English. */
export function englishOnly(body: string): string {
  const at = body.search(/^#{1,2}[ \t]+En español[ \t]*\r?$/m);

  return at < 0 ? body : body.slice(0, at).replace(/\s*(\r?\n-{3,})?\s*$/, "\n");
}

/** Newest first: by version, a pre-release after its release. */
export function newestFirst(a: ReleaseNote, b: ReleaseNote): number {
  if (a.version === b.version) return 0;

  return isNewerVersion(a.version, b.version) ? 1 : -1;
}

/**
 * LISTS merged by version, later lists over earlier ones (bundled, then kept, then GitHub's): a later
 * one's text, date and page win, and what it lacks is kept. Every text comes out in English only.
 */
export function mergeNotes(...lists: ReleaseNote[][]): ReleaseNote[] {
  const byVersion = new Map<string, ReleaseNote>();

  for (const list of lists) {
    for (const note of list) {
      const was = byVersion.get(note.version);

      byVersion.set(
        note.version,
        was
          ? {
              ...was,
              ...note,
              body: note.body || was.body,
              date: note.date ?? was.date,
              url: note.url ?? was.url,
              published: note.published || was.published,
              name: note.published ? note.name : was.published ? was.name : note.name,
            }
          : { ...note },
      );
    }
  }

  return [...byVersion.values()]
    .map((n) => ({ ...n, body: englishOnly(n.body) }))
    .sort(newestFirst);
}

export type NoteState = "installed" | "available" | "newer" | "older";

/**
 * NOTE beside the INSTALLED version: the one installed; "available", a newer full release (what the
 * updater offers); "newer", a newer one the updater does not offer (a pre-release, not published yet).
 */
export function noteState(note: ReleaseNote, installed: string | null): NoteState {
  if (!installed) return "older";
  if (versionOfTag(installed) === note.version) return "installed";
  if (!isNewerVersion(versionOfTag(installed), note.version)) return "older";

  return note.published && !note.prerelease ? "available" : "newer";
}

/** The notes newer than FROM up to TO (TO's included), newest first; FROM null: TO's alone. */
export function notesBetween(notes: ReleaseNote[], from: string | null, to: string): ReleaseNote[] {
  const top = versionOfTag(to);

  return notes.filter((n) => {
    if (n.version === top) return true;
    if (isNewerVersion(top, n.version)) return false;

    return from !== null && isNewerVersion(versionOfTag(from), n.version);
  });
}

/**
 * What to show once after an update, at a start: the versions after SEEN (the version whose notes were
 * last shown here) up to INSTALLED. No SEEN yet: a launcher set up before (one updated from a version
 * without this) shows INSTALLED's notes, a first install shows nothing. Null: nothing to show.
 */
export function afterUpdate(
  seen: string | null,
  installed: string,
  setUpBefore: boolean,
): { since: string | null } | null {
  if (seen === null) return setUpBefore ? { since: null } : null;

  return isNewerVersion(seen, installed) ? { since: seen } : null;
}

// ---- kept in this computer's storage --------------------------------------------------------------

export interface KeptNotes {
  /** When GitHub answered, in ms since 1970. */
  fetchedAt: number;
  notes: ReleaseNote[];
}

export const KEPT_KEY = "commando-release-notes";

export const SEEN_KEY = "commando-notes-seen";

export function readKept(storage: Pick<Storage, "getItem"> | null): KeptNotes | null {
  try {
    const kept = JSON.parse(storage?.getItem(KEPT_KEY) ?? "null") as KeptNotes | null;

    if (!kept || typeof kept.fetchedAt !== "number" || !Array.isArray(kept.notes)) return null;

    return {
      fetchedAt: kept.fetchedAt,
      notes: kept.notes.filter(
        (n) => typeof (n as ReleaseNote | null)?.version === "string" && typeof n.body === "string",
      ),
    };
  } catch {
    return null;
  }
}

/** How long GitHub's answer stands before the page asks again (its hourly limit is shared). */
export const FRESH_MS = 60 * 60 * 1000;

/** One request for every release of REPO: no token, no cookies, no referrer. */
export async function fetchReleases(
  repo: string = COMMANDO_REPO,
  fetcher: typeof fetch = fetch,
): Promise<ReleaseNote[]> {
  let res: Response;

  try {
    res = await fetcher(`https://api.github.com/repos/${repo}/releases?per_page=100`, {
      headers: { Accept: "application/vnd.github+json" },
      credentials: "omit",
      // Asked again each time (GitHub's answer is kept a minute by the webview otherwise: Refresh would
      // show it as new even offline); an answer that did not change comes back as 304, from the cache.
      cache: "no-cache",
      referrerPolicy: "no-referrer",
      signal: AbortSignal.timeout(6000),
    });
  } catch {
    throw new Error("offline");
  }

  if (!res.ok) {
    throw new Error(
      res.status === 403 || res.status === 429 ? "limit" : `GitHub answered ${res.status}`,
    );
  }

  return fromGitHub((await res.json()) as GitHubRelease[]);
}

// ---- words ----------------------------------------------------------------------------------------

export const NOTES_TEXT = {
  tab: "What's new",
  title: "What's new",
  lead: "Every version of OpenRAC: Commando, newest first.",
  installed: "Installed",
  available: "Available",
  newer: "Newer",
  prerelease: "Pre-release",
  fullNotes: "Full notes",
  onGitHub: "On GitHub",
  refresh: "Refresh",
  checking: "Checking GitHub…",
  fromGitHub: (when: string) => `Up to date with GitHub · checked ${when}`,
  offline: "GitHub could not be reached: these are the notes saved on this computer.",
  limit: "GitHub's hourly limit is used up: these are the notes saved on this computer.",
  failed: (why: string) => `GitHub could not be read (${why}): these are the saved notes.`,
  savedAt: (when: string) => `Saved ${when}.`,
  bundledOnly: "Only the notes that came with this version are here so far.",
  updateReady: (v: string) => `Version ${v} is ready to install.`,
  seeUpdate: "See the update",
  none: "No patch notes yet.",
  newTitle: (v: string) => `What's new in ${v}`,
  newLead: "The launcher has been updated. This is what changed:",
  allNotes: "All patch notes",
  ok: "OK",
  since: "Since your version",
} as const;

/** ISO as a short date: `28 Nov 2026`. */
export function shortDate(iso: string): string {
  const d = new Date(iso);

  if (Number.isNaN(d.getTime())) return "";

  return d.toLocaleDateString("en-GB", { day: "numeric", month: "short", year: "numeric" });
}

/** How long ago AT was: `just now`, `5 min ago`, `3 h ago`, else its date. */
export function ago(at: number, now: number): string {
  const min = Math.max(0, Math.round((now - at) / 60_000));

  if (min < 1) return "just now";
  if (min < 60) return `${min} min ago`;
  const h = Math.round(min / 60);

  if (h < 24) return `${h} h ago`;

  return shortDate(new Date(at).toISOString());
}
