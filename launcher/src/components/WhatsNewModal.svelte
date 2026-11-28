<script lang="ts">
  // Once, at the first start after an update: the notes of the version just installed (and of any
  // skipped since the last ones shown), with the way to every version's notes (pages/WhatsNew.svelte).
  // It waits while the update's window is open or a game runs.
  import { app } from "$lib/app.svelte";
  import { modal } from "$lib/portal";
  import { NOTES_TEXT, notesBetween, noteState } from "$lib/releaseNotes";
  import { markNotesSeen, releaseNotes } from "$lib/releaseNotes.svelte";

  import Icon from "./Icon.svelte";
  import ReleaseNote from "./ReleaseNote.svelte";

  const t = $derived(NOTES_TEXT[releaseNotes.lang]);
  const shown = $derived(
    !!releaseNotes.afterUpdate &&
      !!app.config?.setupComplete &&
      !app.showUpdateModal &&
      !app.game?.running,
  );
  const notes = $derived(
    releaseNotes.afterUpdate
      ? notesBetween(
          releaseNotes.list,
          releaseNotes.afterUpdate.since,
          releaseNotes.afterUpdate.version,
        )
      : [],
  );

  function close(toAll = false) {
    const after = releaseNotes.afterUpdate;

    if (after) markNotesSeen(after.version);
    releaseNotes.afterUpdate = null;
    if (toAll) app.page = "notes";
  }

  function onkeydown(e: KeyboardEvent) {
    if (shown && e.key === "Escape") close();
  }
</script>

<svelte:window {onkeydown} />

{#if shown && releaseNotes.afterUpdate}
  {@const after = releaseNotes.afterUpdate}
  <div class="overlay" role="presentation" use:modal>
    <button
      class="backdrop"
      onclick={() => {
        close();
      }}
      tabindex="-1"
      aria-label="Close"
    ></button>
    <div
      class="modal rise"
      role="dialog"
      aria-modal="true"
      aria-labelledby="whats-new-title"
      tabindex="-1"
    >
      <div class="header">
        <div class="title-row">
          <Icon name="spark" size={20} />
          <h2 id="whats-new-title">{t.newTitle(after.version)}</h2>
        </div>
        <button
          class="close-btn"
          onclick={() => {
            close();
          }}
          aria-label="Close"><Icon name="x" size={16} /></button
        >
      </div>
      <div class="body">
        <p class="lead">{t.newLead}</p>
        {#each notes as note (note.version)}
          <ReleaseNote {note} state={noteState(note, app.info?.version ?? null)} compact />
        {:else}
          <p class="lead">{t.none}</p>
        {/each}
      </div>
      <div class="actions">
        <button
          class="btn-cancel"
          onclick={() => {
            close(true);
          }}>{t.allNotes}</button
        >
        <button
          class="primary"
          onclick={() => {
            close();
          }}>{t.ok}</button
        >
      </div>
    </div>
  </div>
{/if}

<style>
  .overlay {
    position: fixed;
    inset: 0;
    z-index: 100;
    display: flex;
    align-items: center;
    justify-content: center;
    padding: 24px;
  }

  .backdrop {
    position: absolute;
    inset: 0;
    width: 100%;
    height: 100%;
    border: none;
    border-radius: 0;
    padding: 0;
    background: color-mix(in srgb, var(--ink-deep) 75%, transparent);
    backdrop-filter: blur(4px);
    cursor: default;
  }

  .modal {
    position: relative;
    z-index: 1;
    width: 100%;
    max-width: 620px;
    max-height: 100%;
    background: var(--card);
    --control: var(--control-card);
    --control-hi: var(--control-card-hi);
    border-radius: var(--radius);
    box-shadow: var(--shadow);
    display: flex;
    flex-direction: column;
    overflow: hidden;
  }

  .modal:focus {
    outline: none;
  }

  .header,
  .actions {
    flex: none;
    display: flex;
    align-items: center;
    padding: 16px 24px;
    background: var(--card-hi);
  }

  .header {
    justify-content: space-between;
    border-bottom: 1px solid var(--line);
  }

  .actions {
    justify-content: flex-end;
    gap: 12px;
    border-top: 1px solid var(--line);
  }

  .title-row {
    display: flex;
    align-items: center;
    gap: 10px;
    color: var(--amber);
  }

  .title-row h2 {
    margin: 0;
    font-size: 1.125rem;
    font-family: var(--font-head);
    font-weight: 600;
    color: var(--text);
  }

  .close-btn {
    background: transparent;
    box-shadow: none;
    border: none;
    color: var(--dim);
    padding: 4px 8px;
  }

  .body {
    padding: 18px 24px;
    display: flex;
    flex-direction: column;
    gap: 12px;
    max-height: 460px;
    min-height: 0;
    overflow-y: auto;
  }

  .lead {
    margin: 0;
    color: var(--soft);
    font-size: 0.875rem;
  }

  .btn-cancel {
    background: transparent;
    box-shadow: none;
    color: var(--soft);
    font-size: 0.875rem;
  }
</style>
