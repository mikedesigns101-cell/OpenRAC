// The patch notes the pages share (pages/WhatsNew.svelte, the update's window, the notes shown once
// after an update): the installer's copy and the kept one at once, GitHub's answer when asked
// (releaseNotes.ts).

import { inTauri } from "./api";
import {
  afterUpdate,
  COMMANDO_REPO,
  fetchReleases,
  FRESH_MS,
  fromBundled,
  KEPT_KEY,
  type KeptNotes,
  type Lang,
  LANG_KEY,
  mergeNotes,
  readKept,
  SEEN_KEY,
} from "./releaseNotes";

// The installer's copy, read into the page when it is built (an empty folder: none).
const bundledFiles = import.meta.glob<string>("../assets/commando-notes/*.md", {
  query: "?raw",
  import: "default",
  eager: true,
});
const BUNDLED = fromBundled(bundledFiles);

function storage(): Storage | null {
  try {
    return localStorage;
  } catch {
    return null;
  }
}

const kept = readKept(storage());

function keptLang(): Lang {
  try {
    return storage()?.getItem(LANG_KEY) === "es" ? "es" : "en";
  } catch {
    return "en";
  }
}

export const releaseNotes = $state({
  list: mergeNotes(BUNDLED, kept?.notes ?? []),
  /** When GitHub last answered (this start or a kept answer); 0: never. */
  fetchedAt: kept?.fetchedAt ?? 0,
  loading: false,
  /** Why the last look at GitHub failed: "offline", "limit" or GitHub's answer; null: it did not. */
  error: null as string | null,
  lang: keptLang(),
  /** The notes to show once, after an update (afterUpdate), until they are put away. */
  afterUpdate: null as { since: string | null; version: string } | null,
});

export function setNotesLang(lang: Lang) {
  releaseNotes.lang = lang;

  try {
    storage()?.setItem(LANG_KEY, lang);
  } catch {
    // Not kept: English again at the next start.
  }
}

let looking: Promise<void> | null = null;

/** Asks GitHub for the releases, unless it answered within the hour (FORCE: asks anyway). */
export function loadReleaseNotes(force = false): Promise<void> {
  if (!force && Date.now() - releaseNotes.fetchedAt < FRESH_MS && !releaseNotes.error) {
    return Promise.resolve();
  }

  looking ??= look().finally(() => {
    looking = null;
  });

  return looking;
}

async function look() {
  releaseNotes.loading = true;

  try {
    // The browser preview's ?offline: no connection, as the update's look has it (mock.ts).
    if (!inTauri && new URLSearchParams(location.search).has("offline")) throw new Error("offline");
    const found = await fetchReleases(COMMANDO_REPO);
    const at = Date.now();

    releaseNotes.list = mergeNotes(BUNDLED, found);
    releaseNotes.fetchedAt = at;
    releaseNotes.error = null;

    try {
      storage()?.setItem(
        KEPT_KEY,
        JSON.stringify({ fetchedAt: at, notes: found } satisfies KeptNotes),
      );
    } catch {
      // Not kept: the installer's copy is still there offline.
    }
  } catch (e) {
    releaseNotes.error = e instanceof Error ? e.message : String(e);
  } finally {
    releaseNotes.loading = false;
  }
}

/** At a start: the notes of an update just installed, to show once (afterUpdate). */
export function lookAfterUpdate(installed: string | undefined, setUpBefore: boolean) {
  if (!installed) return;
  let seen: string | null;

  try {
    seen = storage()?.getItem(SEEN_KEY) ?? null;
  } catch {
    return;
  }

  const show = afterUpdate(seen, installed, setUpBefore);

  if (show) releaseNotes.afterUpdate = { ...show, version: installed };
  else if (seen !== installed) markNotesSeen(installed);
}

/** VERSION's notes were shown: not again at the next start. */
export function markNotesSeen(version: string) {
  try {
    storage()?.setItem(SEEN_KEY, version);
  } catch {
    // Not kept: shown again at the next start.
  }
}
