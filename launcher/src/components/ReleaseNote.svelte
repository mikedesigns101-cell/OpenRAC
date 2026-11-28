<script lang="ts">
  // One release's notes: its number, date and marks (installed, available, pre-release), what changed,
  // and the rest of the download page's text folded under "Full notes" (lib/markdown.ts splitNotes).
  import { api } from "$lib/api";
  import { parseMarkdown, splitNotes } from "$lib/markdown";
  import {
    bodyIn,
    NOTES_TEXT,
    type NoteState,
    type ReleaseNote,
    shortDate,
  } from "$lib/releaseNotes";
  import { releaseNotes } from "$lib/releaseNotes.svelte";

  import Markdown from "./Markdown.svelte";

  let {
    note,
    state = "older",
    compact = false,
  }: { note: ReleaseNote; state?: NoteState; compact?: boolean } = $props();

  const t = $derived(NOTES_TEXT[releaseNotes.lang]);
  const body = $derived(bodyIn(note, releaseNotes.lang));
  const parts = $derived(splitNotes(parseMarkdown(body.text)));
</script>

<article
  class="release"
  class:compact
  class:installed={state === "installed"}
  class:available={state === "available"}
>
  <header>
    <span class="version">{note.version}</span>
    {#if state === "installed"}<span class="chip installed">{t.installed}</span>{/if}
    {#if state === "available"}<span class="chip available">{t.available}</span>{/if}
    {#if state === "newer"}<span class="chip">{t.newer}</span>{/if}
    {#if note.prerelease}<span class="chip quiet">{t.prerelease}</span>{/if}
    <span class="date">{note.date ? shortDate(note.date, releaseNotes.lang) : t.noDate}</span>
    {#if note.url && !compact}
      {@const url = note.url}
      <button class="link gh" onclick={() => void api.openUrl(url)}>{t.onGitHub}</button>
    {/if}
  </header>

  {#if !body.translated && releaseNotes.lang === "es"}<p class="lang-note">{t.inEnglish}</p>{/if}

  {#each parts.main as part, i (i)}
    <Markdown
      blocks={part.heading
        ? [{ t: "h", level: 2, children: part.heading }, ...part.blocks]
        : part.blocks}
    />
  {/each}

  {#if parts.rest.length && !compact}
    <details class="rest">
      <summary>{t.fullNotes}</summary>
      <div class="rest-parts">
        {#each parts.rest as part, i (i)}
          <Markdown
            blocks={part.heading
              ? [{ t: "h", level: 2, children: part.heading }, ...part.blocks]
              : part.blocks}
          />
        {/each}
      </div>
    </details>
  {/if}
</article>

<style>
  .release {
    display: flex;
    flex-direction: column;
    gap: 10px;
    padding: 18px 20px;
    border-radius: var(--radius);
    background: var(--card);
    border: 1px solid var(--line);
  }

  .release.installed {
    border-color: color-mix(in srgb, var(--amber) 55%, transparent);
    box-shadow: 0 0 0 1px color-mix(in srgb, var(--amber) 18%, transparent) inset;
  }

  .release.available {
    border-color: color-mix(in srgb, var(--ok) 50%, transparent);
  }

  .release.compact {
    padding: 12px 14px;
    background: var(--ink-deep);
    border-color: transparent;
    box-shadow: none;
  }

  header {
    display: flex;
    align-items: center;
    flex-wrap: wrap;
    gap: 8px 10px;
  }

  .version {
    font-family: var(--font-head);
    font-size: 1.125rem;
    font-weight: 700;
    color: var(--text);
    letter-spacing: 0.03em;
  }

  .compact .version {
    font-size: 0.95rem;
  }

  .chip {
    font-size: 0.6875rem;
    font-weight: 700;
    text-transform: uppercase;
    letter-spacing: 0.06em;
    padding: 2px 8px;
    border-radius: 999px;
    color: var(--soft);
    background: color-mix(in srgb, var(--soft) 14%, transparent);
  }

  .chip.installed {
    color: var(--amber);
    background: color-mix(in srgb, var(--amber) 16%, transparent);
  }

  .chip.available {
    color: var(--ok);
    background: color-mix(in srgb, var(--ok) 16%, transparent);
  }

  .chip.quiet {
    color: var(--dim);
  }

  .date {
    font-size: 0.8125rem;
    color: var(--dim);
  }

  .link {
    border: 0;
    background: none;
    box-shadow: none;
    padding: 0;
    min-height: 0;
    color: var(--amber);
    font-size: 0.8125rem;
  }

  .gh {
    margin-left: auto;
  }

  .lang-note {
    margin: 0;
    font-size: 0.75rem;
    color: var(--dim);
    font-style: italic;
  }

  .rest-parts {
    display: flex;
    flex-direction: column;
    gap: 10px;
  }

  .rest summary {
    cursor: pointer;
    font-size: 0.8125rem;
    color: var(--soft);
    margin-bottom: 8px;
  }

  @media (hover: hover) {
    :global(html:where(:not([data-input="pad"]))) .rest summary:hover {
      color: var(--text);
    }
  }
</style>
