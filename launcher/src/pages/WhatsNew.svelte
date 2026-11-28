<script lang="ts">
  // OpenRAC: Commando's "What's new": every version's patch notes, newest first, the installed one and
  // the ones the updater offers marked (lib/releaseNotes.ts). Read from GitHub when the page opens (at
  // most once an hour, or on Refresh), from the kept copy and the installer's own copy offline.
  import ReleaseNote from "$components/ReleaseNote.svelte";
  import { app } from "$lib/app.svelte";
  import { ago, type Lang, NOTES_TEXT, noteState } from "$lib/releaseNotes";
  import { loadReleaseNotes, releaseNotes, setNotesLang } from "$lib/releaseNotes.svelte";

  const t = $derived(NOTES_TEXT[releaseNotes.lang]);
  const installed = $derived(app.info?.version ?? null);
  let now = $state(Date.now());

  $effect(() => {
    void loadReleaseNotes().then(() => (now = Date.now()));
  });

  const status = $derived.by(() => {
    if (releaseNotes.loading) return t.checking;
    const saved = releaseNotes.fetchedAt
      ? ` ${t.savedAt(ago(releaseNotes.fetchedAt, now, releaseNotes.lang))}`
      : ` ${t.bundledOnly}`;

    if (releaseNotes.error === "offline") return t.offline + saved;
    if (releaseNotes.error === "limit") return t.limit + saved;
    if (releaseNotes.error) return t.failed(releaseNotes.error) + saved;
    if (releaseNotes.fetchedAt)
      return t.fromGitHub(ago(releaseNotes.fetchedAt, now, releaseNotes.lang));

    return "";
  });

  const LANGS: { id: Lang; label: string }[] = [
    { id: "en", label: "English" },
    { id: "es", label: "Español" },
  ];
</script>

<div class="whats-new">
  <div class="top">
    <div class="titles">
      <h1>{t.title}</h1>
      <p class="lead">{t.lead}</p>
    </div>
    <div class="tools">
      <div class="segmented" role="radiogroup" aria-label="Language / Idioma">
        {#each LANGS as l (l.id)}
          <button
            role="radio"
            aria-checked={releaseNotes.lang === l.id}
            onclick={() => {
              setNotesLang(l.id);
            }}>{l.label}</button
          >
        {/each}
      </div>
      <button
        class="refresh"
        disabled={releaseNotes.loading}
        onclick={() => void loadReleaseNotes(true).then(() => (now = Date.now()))}
        >{t.refresh}</button
      >
    </div>
  </div>

  {#if status}
    <p class="status" class:warn={!!releaseNotes.error} role="status">{status}</p>
  {/if}

  {#if app.update && !app.update.missingBuild}
    {@const update = app.update}
    <div class="update-banner">
      <span>{t.updateReady(update.version)}</span>
      <button class="primary" onclick={() => (app.showUpdateModal = true)}>{t.seeUpdate}</button>
    </div>
  {/if}

  {#if releaseNotes.list.length}
    <div class="list">
      {#each releaseNotes.list as note (note.version)}
        <ReleaseNote {note} state={noteState(note, installed)} />
      {/each}
    </div>
  {:else}
    <section class="panel"><p class="muted">{t.none}</p></section>
  {/if}
</div>

<style>
  .whats-new {
    display: flex;
    flex-direction: column;
    gap: 14px;
    max-width: 880px;
    margin: 0 auto;
    padding: 8px 4px 32px;
  }

  .top {
    display: flex;
    align-items: flex-end;
    justify-content: space-between;
    flex-wrap: wrap;
    gap: 12px 20px;
  }

  h1 {
    margin: 0;
    font-family: var(--font-head);
    font-size: 1.5rem;
    font-weight: 700;
    letter-spacing: 0.04em;
    color: var(--text);
  }

  .lead {
    margin: 4px 0 0;
    color: var(--soft);
    font-size: 0.875rem;
  }

  .tools {
    display: flex;
    align-items: center;
    gap: 10px;
  }

  .refresh {
    font-size: 0.8125rem;
  }

  .status {
    margin: 0;
    font-size: 0.8125rem;
    color: var(--dim);
  }

  .status.warn {
    color: var(--warn);
  }

  .update-banner {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    padding: 12px 16px;
    border-radius: var(--radius-sm);
    background: color-mix(in srgb, var(--ok) 12%, transparent);
    border: 1px solid color-mix(in srgb, var(--ok) 40%, transparent);
    color: var(--text);
    font-size: 0.875rem;
  }

  .list {
    display: flex;
    flex-direction: column;
    gap: 12px;
  }
</style>
