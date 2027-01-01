<script lang="ts">
  // Send report: one button that posts a crash report to our private mailbox
  // (core/src/report_send.rs), with an optional line about what the player was doing and, under
  // "What is sent", the very text that goes. Nothing is sent until the button is pressed; a report
  // already sent says so instead of going again. Its parent shows it only with a mailbox
  // (api.reportMailbox). With `ask` it is the player's own words that go (FeedbackModal.svelte): a
  // box to write them in, and nothing to send while it is empty. Its parent keeps the words (`note`)
  // until they went, and hears that they are on their way or there (`busy`).
  import { onDestroy } from "svelte";

  import Icon from "$components/Icon.svelte";
  import { api } from "$lib/api";
  import { app, toast } from "$lib/app.svelte";

  let {
    game,
    file,
    ask,
    note = $bindable(""),
    busy = $bindable(false),
  }: { game: string; file: string; ask?: string; note?: string; busy?: boolean } = $props();

  /** Closed while it was being sent: a toast says how it went. */
  let closed = false;
  onDestroy(() => {
    closed = true;
    if (!sending) busy = false;
  });
  let sending = $state(false);
  let error = $state<string | null>(null);
  /** The code this very press got back: thanked for. */
  let thanks = $state<string | null>(null);
  /** The code it went as before (another day, or from the other place with this button). */
  let before = $state<string | null>(null);
  let open = $state(false);
  let text = $state<string | null>(null);
  /** The file that text is of. */
  let shown = "";

  $effect(() => {
    if (app.reportsChanged >= 0 && game)
      void api
        .reportSent(game, file)
        .then((code) => (before = code))
        .catch(() => (before = null));
  });

  // The text of What is sent, read again as the note changes while it is open.
  $effect(() => {
    if (!open) return;
    const line = note;
    const what = file;

    if (what !== shown) text = null;
    shown = what;
    let live = true;
    const show = (t: string) => {
      if (live) text = t;
    };
    const timer = setTimeout(() => {
      void api
        .reportPreview(game, what, line)
        .then(show)
        .catch((e: unknown) => {
          show(String(e));
        });
    }, 250);

    return () => {
      live = false;
      clearTimeout(timer);
    };
  });

  async function send() {
    sending = busy = true;
    error = null;

    try {
      thanks = await api.reportSend(game, file, note);
      if (ask) note = "";
      app.reportsChanged++; // the other button for the same report says it went
      if (closed) busy = false;
      if (ask && closed) toast(`Sent. Thank you! Report ${thanks}`);
    } catch (e) {
      error = e instanceof Error ? e.message : String(e);
      busy = false;
      if (ask && closed) toast(`Not sent. ${error}`, "error");
    } finally {
      sending = false;
    }
  }
</script>

<div class="send">
  {#if thanks}
    <p class="done" role="status">
      <Icon name="check" size={16} /><span
        >Sent. Thank you! Report <strong class="mono">{thanks}</strong></span
      >
    </p>
    {#if ask}
      <div class="line">
        <button
          onclick={() => {
            thanks = null;
            busy = false;
          }}>Write another</button
        >
      </div>
    {/if}
  {:else if before}
    <div class="line">
      <button disabled>
        <Icon name="check" size={16} />Already sent
      </button>
      <span class="code">Report <strong class="mono">{before}</strong></span>
    </div>
  {:else}
    {#if ask}
      <textarea
        rows="6"
        maxlength="2000"
        bind:value={note}
        disabled={busy}
        aria-label={ask}
        placeholder={`${ask} Add your Discord name if you would like an answer.`}></textarea>
    {/if}
    <div class="line">
      <button
        class="primary"
        onclick={() => void send()}
        disabled={busy || (!!ask && !note.trim())}
      >
        {#if sending}<span class="spinner"></span>Sending…{:else}<Icon
            name="upload"
            size={16}
          />{error ? "Try again" : ask ? "Send" : "Send report"}{/if}
      </button>
      {#if !ask}
        <input
          type="text"
          maxlength="500"
          bind:value={note}
          disabled={sending}
          aria-label="What were you doing? (optional)"
          placeholder="What were you doing? (optional)"
        />
      {/if}
    </div>
    {#if error}<p class="error" role="alert">{error}</p>{/if}
    <details ontoggle={(e) => (open = e.currentTarget.open)}>
      <summary>What is sent</summary>
      <p class="hint">
        This text, packed, and nothing else: no saves, nothing from your disc{ask
          ? ""
          : ", not your name"}.
      </p>
      {#if text === null}
        <p class="hint"><span class="spinner"></span>Reading the report…</p>
      {:else}
        <!-- svelte-ignore a11y_no_noninteractive_tabindex (a scrolling box is read with the keys) -->
        <pre class="mono" tabindex="0">{text}</pre>
      {/if}
    </details>
  {/if}
</div>

<style>
  .send {
    display: flex;
    flex-direction: column;
    gap: 8px;
    min-width: 0;
  }

  .line {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 10px;
  }

  /* Beside the button while there is room, under it in a narrow window. */
  input {
    flex: 1 1 260px;
    min-width: 0;
    max-width: 460px;
    padding: 9px 12px;
  }

  textarea {
    width: 100%;
    padding: 10px 12px;
    resize: vertical;
  }

  .done {
    display: flex;
    align-items: center;
    gap: 8px;
    margin: 0;
    color: var(--ok);
    font-size: 0.9375rem;
  }

  .code {
    font-size: 0.875rem;
    color: var(--body);
  }

  .error {
    margin: 0;
    font-size: 0.875rem;
    color: var(--err);
  }

  details {
    font-size: 0.875rem;
    color: var(--soft);
  }

  summary {
    cursor: pointer;
    color: var(--lav);
    width: fit-content;
  }

  summary:focus-visible {
    outline: 2px solid var(--amber);
    outline-offset: 2px;
    border-radius: 4px;
  }

  .hint {
    margin: 8px 0 0;
    font-size: 0.8125rem;
  }

  pre {
    margin: 8px 0 0;
    padding: 10px 12px;
    max-height: 240px;
    overflow: auto;
    border-radius: var(--radius-sm);
    background: var(--ink-deep);
    color: var(--body);
    font-size: 0.75rem;
    white-space: pre-wrap;
    overflow-wrap: anywhere;
  }
</style>
