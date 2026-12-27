<script lang="ts">
  // OpenRAC: Commando's discs panel: the three discs it needs (Going Commando, Up Your Arsenal and
  // Deadlocked, NTSC-U), each with its serial and whether the launcher has it. Going Commando's
  // is set up by the main button; the other two are found in the games folder or chosen here, and
  // only an image with the right serial is taken. With one missing, Play is blocked and says which
  // (lib/commandoDiscs.svelte.ts). English, with Spanish as an option.
  import { api, pickIso } from "$lib/api";
  import { app, guard } from "$lib/app.svelte";
  import {
    chooseExtraDisc,
    type DiscLang,
    discLang,
    discSlots,
    GO_BACK,
    GO_BACK_URL,
    missingMessage,
    setDiscLang,
    showUpdaterNote,
    UPDATER_NOTE,
  } from "$lib/commandoDiscs.svelte";
  import { foundDisc } from "$lib/player.svelte";

  import Icon from "./Icon.svelte";

  const game = $derived(app.library?.games.find((g) => g.id === "rac2") ?? null);
  const setUp = $derived(game?.install?.extracted ?? null);
  const slots = $derived(
    discSlots(setUp ? (game?.install?.dir ?? "set up") : (foundDisc("rac2")?.path ?? null)),
  );
  const missing = $derived(missingMessage(slots));
  const es = $derived(discLang.value === "es");
  const LANGS: DiscLang[] = ["en", "es"];

  async function choose(key: string) {
    const slot = slots.find((s) => s.key === key);

    if (!slot) return;
    const image = await guard(
      pickIso(es ? `Elige el disco de ${slot.title.es}` : `Choose the ${slot.title.en} disc`),
    );

    if (typeof image === "string" && (await chooseExtraDisc(slot, image))) await api.scanDiscs();
  }
</script>

<section class="panel discs" aria-labelledby="discs-title" data-testid="commando-discs">
  <div class="head">
    <h2 id="discs-title">{es ? "Tus tres discos" : "Your three discs"}</h2>
    <span class="lang" role="group" aria-label="Language">
      {#each LANGS as lang (lang)}
        <button
          class="chip"
          class:on={discLang.value === lang}
          aria-pressed={discLang.value === lang}
          onclick={() => {
            setDiscLang(lang);
          }}>{lang === "en" ? "English" : "Español"}</button
        >
      {/each}
    </span>
  </div>
  <p class="muted">
    {es
      ? "OpenRAC: Commando necesita los tres discos (NTSC-U). Sin ellos no se juega."
      : "OpenRAC: Commando needs all three discs (NTSC-U). It cannot be played without them."}
  </p>
  {#if showUpdaterNote(!!setUp, slots)}
    <div class="update" data-testid="commando-discs-update">
      <p>{UPDATER_NOTE[discLang.value]}</p>
      <p>{GO_BACK[discLang.value].text}</p>
      <button onclick={() => void guard(api.openUrl(GO_BACK_URL))}
        >{GO_BACK[discLang.value].button}</button
      >
    </div>
  {/if}
  <ul>
    {#each slots as slot (slot.key)}
      <li class:ok={!!slot.path} class:bad={!slot.path}>
        <Icon name={slot.path ? "check" : "warn"} size={16} />
        <span class="name"
          >{slot.title[discLang.value]} <small class="mono">{slot.serial}</small></span
        >
        {#if slot.setUpByLauncher}
          <span class="muted">
            {slot.path
              ? es
                ? "preparado"
                : "set up"
              : es
                ? "usa el botón principal"
                : "use the main button"}
          </span>
        {:else}
          <button onclick={() => void choose(slot.key)}>
            {slot.path ? (es ? "Cambiar…" : "Change…") : es ? "Elegir .iso…" : "Choose .iso…"}
          </button>
        {/if}
      </li>
    {/each}
  </ul>
  {#if missing}<p class="problem" role="alert" data-testid="commando-discs-error">{missing}</p>{/if}
</section>

<style>
  .head {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
  }

  .head h2 {
    margin: 0;
  }

  .lang {
    display: flex;
    gap: 6px;
  }

  .chip.on {
    outline: 1px solid var(--ok);
  }

  ul {
    list-style: none;
    margin: 8px 0 0;
    padding: 0;
    display: flex;
    flex-direction: column;
    gap: 8px;
  }

  li {
    display: flex;
    align-items: center;
    gap: 10px;
  }

  li.ok {
    color: var(--ok);
  }

  li.bad {
    color: var(--warn);
  }

  .name {
    flex: 1;
    color: var(--tx);
  }

  .update {
    margin: 8px 0 0;
    padding: 8px 12px;
    border-left: 3px solid var(--warn);
    color: var(--tx);
  }

  .update p {
    margin: 0 0 8px;
  }

  .problem {
    margin: 10px 0 0;
    color: var(--warn);
    font-weight: 600;
  }
</style>
