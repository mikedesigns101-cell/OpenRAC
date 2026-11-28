<script lang="ts">
  // Release notes' Markdown (lib/markdown.ts) drawn with Svelte's own elements: never HTML from the
  // text. A link opens in the system's browser, and only when it is http(s).
  import { api } from "$lib/api";
  import type { Block, Inline } from "$lib/markdown";

  let { blocks }: { blocks: Block[] } = $props();

  function open(e: MouseEvent, href: string) {
    e.preventDefault();
    void api.openUrl(href);
  }
</script>

{#snippet inline(
  list: Inline[],
)}{#each list as n, i (i)}{#if n.t === "text"}{n.text}{:else if n.t === "br"}<br
      />{:else if n.t === "code"}<code>{n.text}</code>{:else if n.t === "b"}<strong
        >{@render inline(n.children)}</strong
      >{:else if n.t === "i"}<em>{@render inline(n.children)}</em
      >{:else if "href" in n && n.href}{@const href = n.href}<a
        {href}
        title={href}
        onclick={(e) => {
          open(e, href);
        }}>{@render inline(n.children)}</a
      >{:else}{@render inline(n.children)}{/if}{/each}{/snippet}

<div class="md">
  {#each blocks as b, i (i)}
    {#if b.t === "h"}
      {#if b.level === 1}<h3>{@render inline(b.children)}</h3>
      {:else if b.level === 2}<h4>{@render inline(b.children)}</h4>
      {:else}<h5>{@render inline(b.children)}</h5>{/if}
    {:else if b.t === "p"}
      <p>{@render inline(b.children)}</p>
    {:else if b.t === "hr"}
      <hr />
    {:else if b.t === "ul"}
      <ul>
        {#each b.items as item, j (j)}<li>{@render inline(item)}</li>{/each}
      </ul>
    {:else}
      <ol>
        {#each b.items as item, j (j)}<li>{@render inline(item)}</li>{/each}
      </ol>
    {/if}
  {/each}
</div>

<style>
  .md {
    color: var(--body);
    font-size: 0.875rem;
    line-height: 1.55;
    overflow-wrap: anywhere;
  }

  .md > :first-child {
    margin-top: 0;
  }

  .md > :last-child {
    margin-bottom: 0;
  }

  h3,
  h4,
  h5 {
    margin: 14px 0 6px;
    color: var(--text);
    font-family: var(--font-head);
    font-weight: 600;
    letter-spacing: 0.02em;
  }

  h3 {
    font-size: 0.95rem;
  }

  h4 {
    font-size: 0.8125rem;
    text-transform: uppercase;
    color: var(--amber);
  }

  h5 {
    font-size: 0.8125rem;
  }

  p {
    margin: 0 0 8px;
  }

  ul,
  ol {
    margin: 0 0 8px;
    padding-left: 20px;
  }

  li {
    margin: 3px 0;
  }

  li::marker {
    color: var(--amber);
  }

  strong {
    color: var(--text);
    font-weight: 600;
  }

  code {
    font-family: var(--font-mono);
    font-size: 0.8125rem;
    padding: 1px 5px;
    border-radius: var(--radius-xs);
    background: var(--ink-deep);
    color: var(--gold);
  }

  a {
    color: var(--amber);
    text-decoration: underline;
    text-underline-offset: 2px;
  }

  hr {
    border: none;
    border-top: 1px solid var(--line);
    margin: 12px 0;
  }
</style>
