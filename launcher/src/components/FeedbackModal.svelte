<script module lang="ts">
  /** What is written and not sent yet, which kind, and whether it is on its way: closing the window
   *  does not lose it. */
  const draft = $state({ note: "", at: 0, busy: false });
</script>

<script lang="ts">
  // The header's Bugs & suggestions: what the player writes, a bug or an idea, to the same private
  // mailbox as the crash reports (SendReport.svelte, core/src/report_send.rs `WRITTEN`).
  import { COMMANDO } from "$lib/commando";
  import { modal } from "$lib/portal";

  import Icon from "./Icon.svelte";
  import SendReport from "./SendReport.svelte";

  let { onclose }: { onclose: () => void } = $props();

  const KINDS = [
    { file: "bug", label: "Report a bug", ask: "What happened, and where in the game?" },
    { file: "suggestion", label: "Suggest something", ask: "What would you add or change?" },
  ] as const;
  const kind = $derived(KINDS[draft.at] ?? KINDS[0]);
</script>

<svelte:window
  onkeydown={(e) => {
    if (e.key === "Escape") onclose();
  }}
/>

<div class="overlay" role="presentation" use:modal>
  <button class="backdrop" onclick={onclose} tabindex="-1" aria-label="Close"></button>
  <div
    class="modal rise"
    role="dialog"
    aria-modal="true"
    aria-labelledby="feedback-title"
    tabindex="-1"
  >
    <div class="header">
      <h2 id="feedback-title">Bugs & suggestions</h2>
      <button class="close-btn" onclick={onclose} aria-label="Close"
        ><Icon name="x" size={16} /></button
      >
    </div>
    <div class="body">
      <div class="segmented" role="radiogroup" aria-label="What is it?">
        {#each KINDS as k, i (k.file)}
          <button
            role="radio"
            aria-checked={draft.at === i}
            disabled={draft.busy}
            onclick={() => (draft.at = i)}>{k.label}</button
          >
        {/each}
      </div>
      <SendReport
        game={COMMANDO.game}
        file={kind.file}
        ask={kind.ask}
        bind:note={draft.note}
        bind:busy={draft.busy}
      />
    </div>
  </div>
</div>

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
    max-width: 560px;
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

  .header {
    flex: none;
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 16px 24px;
    background: var(--card-hi);
    border-bottom: 1px solid var(--line);
  }

  h2 {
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

  .segmented {
    align-self: flex-start;
  }

  .body {
    padding: 18px 24px;
    display: flex;
    flex-direction: column;
    gap: 14px;
    min-height: 0;
    overflow-y: auto;
  }
</style>
