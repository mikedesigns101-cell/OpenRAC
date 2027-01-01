// What a player can do with a game right now: one answer, used by Android's disc
// shelf and the game's page, so the main button says and does the same thing in both.
import type { IconName } from "$components/Icon.svelte";

import type { ActionView, GameView, VersionView } from "./api";
import { onAndroid, pickFolder, pickIso } from "./api";
import {
  acceptWarning,
  app,
  cancel,
  copyingDisc,
  failedKey,
  forgetWarning,
  gameWindow,
  guard,
  installGame,
  jobs,
  refresh,
  run,
  runChain,
  saveConfig,
  showLaunch,
  toast,
} from "./app.svelte";
import { COMMANDO, ensureCommandoMod, MOD_DISC_STEPS, MOD_MODELS } from "./commando";
import { discSlots, missingMessage } from "./commandoDiscs.svelte";
import { choiceFor, pickVersion } from "./discChoice";
import { onIOS } from "./ios";
import { beforePlay } from "./modAutoUpdate.svelte";
import { phaseLabel } from "./progress";
import type { Job } from "./queue";
import { PLAY_ACTIONS } from "./reports";

export type PlayerKind =
  | "installing" // the disc is being read
  | "set-up" // nothing is set up yet: choose the disc image
  | "unavailable" // set up, but this game has no port to play yet
  | "other-disc" // the player's disc is another version of this game
  | "playing"
  | "return" // Android: the game runs beside the launcher, in a window of its own
  | "building"
  | "play"
  | "build"
  | "levels" // built, but the levels the game draws are not read from the disc yet
  | "rebuild" // not built, and Rebuild can make it again (rebuildSteps)
  | "blocked"; // a port exists but something it needs is missing

export interface PlayerState {
  kind: PlayerKind;
  /** The main button's words. */
  label: string;
  icon: IconName;
  /** One line under the button: what it will do, or why it cannot. While a job runs, its step in plain
   *  words (progress.ts); the page shows that with the job's progress instead (JobProgress.svelte). */
  hint: string;
  /** The hint is shown under the main action too: what it takes is not to be guessed. */
  showHint?: boolean;
  /** The button is the page's main action (orange), not a stop or a dead end. */
  primary: boolean;
  disabled: boolean;
  /** The job the button stops, while one runs. */
  job: Job | null;
  /** A few words for a list: "Ready to play", "Not available yet". */
  status: string;
  tone: "ok" | "warn" | "info";
}

const live = (j: Job) => j.state === "queued" || j.state === "running";

function jobOf(v: VersionView, ids: string[]): Job | null {
  return (
    jobs.list.find(
      (j) =>
        j.scope.kind === "version" && j.scope.key === v.key && ids.includes(j.actionId) && live(j),
    ) ?? null
  );
}

/** The launcher is running V's game, which writes its memory card too. The game with
 *  the player's mods counts too: it is the same program, writing the same card. */
export function isPlaying(v: VersionView): boolean {
  return jobOf(v, PLAY_ACTIONS) !== null;
}

const action = (v: VersionView, id: string): ActionView | null =>
  v.actions.find((a) => a.id === id && a.thisPlatform) ?? null;

/** The one version of GAME this launcher plays, when it plays only one (OpenRAC: Commando: the
 *  mod installs on that disc alone). */
const onlyDisc = (game: string): string | null =>
  COMMANDO.on && game === COMMANDO.game ? COMMANDO.versionKey : null;

/** The image of GAME to set it up from: the one in the player's games folder, if it holds one;
 *  the chosen disc when the launcher knows more than one, from the games folder or the
 *  image it was set up from before. */
export function foundDisc(game: string): { path: string; inFolder: boolean } | null {
  const choice = choiceFor(app.discChoices, game);
  // OpenRAC: Commando sets up its own disc alone, whatever was chosen before.
  const chosen = onlyDisc(game) ?? choice?.chosen;
  const found = app.discs.find((d) => d.game === game && (!chosen || d.version === chosen));

  if (found) return { path: found.path, inFolder: true };
  const picked = choice && chosen ? choice.images[chosen] : undefined;

  return picked ? { path: picked, inFolder: false } : null;
}

const fileName = (path: string) => path.split(/[\\/]/).pop() ?? path;

/**
 * Sets a game up and goes on to what playing needs next without being asked (prepare: the build,
 * then the levels), stopping when it is ready to play. IMAGE: from the games folder; without one
 * the player picks the image.
 */
export async function setUp(game: string, title: string, image?: string): Promise<boolean> {
  if (!(await installGame(game, title, image))) return false;
  await refresh();
  const g = app.library?.games.find((x) => x.id === game);
  const v = g ? playerVersion(g) : null;

  if (v && action(v, "play")?.state !== "planned") await prepare(v);

  return true;
}

/**
 * The player names the folder their PlayStation 2 games are in; every game OpenRAC knows in it
 * that can be played and is not set up yet is set up, one after the other. Resolves to how many
 * games the folder holds (0: none found), or null when no folder was chosen.
 */
export async function chooseGamesFolder(): Promise<number | null> {
  if (onAndroid) {
    // Android's picker gives files, not folders: the player picks a disc image, which is copied
    // into the app's own games folder (the Rust side's default there); its games are set up below.
    if (
      !(await copyingDisc((progress) =>
        guard(pickIso("Select your legitimately obtained disc image", progress)),
      ))
    )
      return null;
  } else {
    const dir = await pickFolder("Choose the folder with your PlayStation 2 games");

    if (!dir || !app.config) return null;
    await saveConfig({ ...app.config, discsDir: dir });
  }

  await refresh();
  const found = [...app.discs];

  if (!found.length) {
    toast("No Ratchet & Clank disc image (.iso or .chd) was found in that folder.", "error");

    return 0;
  }

  if (COMMANDO.on && !found.some((d) => d.version === COMMANDO.versionKey)) {
    toast(`${COMMANDO.name} needs the NTSC-U v1.01 disc: no image of it was found.`, "error");
  }

  for (const disc of found) {
    const only = onlyDisc(disc.game);

    if (only && disc.version !== only) continue;
    const game = app.library?.games.find((g) => g.id === disc.game);
    const version = game?.versions.find((x) => x.key === disc.version);
    const play = version ? action(version, "play") : null;

    if (game && !game.install?.extracted && play && play.state !== "planned") {
      // The game's disc the player chose, when two are known.
      await setUp(disc.game, disc.title, foundDisc(disc.game)?.path ?? disc.path);
    }
  }

  return found.length;
}

/** The version a player means by "this game": the one their set-up disc is, else the first one
 *  whose disc image was found, else the first one that can be played. With two of its
 *  discs known, the one chosen on the game's page (discChoice.ts). */
export function playerVersion(game: GameView): VersionView | null {
  const only = game.versions.find((v) => v.key === onlyDisc(game.id));

  if (only) return only;

  return pickVersion(game.versions, {
    chosen: choiceFor(app.discChoices, game.id)?.chosen,
    own: game.install?.extracted?.version,
    found: app.discs.filter((d) => d.game === game.id).map((d) => d.version),
    playable: (v) => {
      const play = action(v, "play");

      return !!play && play.state !== "planned";
    },
  });
}

/** Play waits for the game's program, which is not there, and this launcher has no step that
 *  builds it (an installer that carries neither, such as Going Commando's in launcher 1.0.0). */
export function missingProgram(v: VersionView): boolean {
  const builds = [action(v, "port-rebuild"), action(v, "port-build")].filter(
    (a) => a?.thisPlatform,
  );

  return !!action(v, "play")?.missingArtifact && builds.length === 0;
}

/** The game is built for this computer: its program is there (on Android, the APK's), whether or
 *  not its levels are ready yet. */
export function isBuilt(game: GameView, v: VersionView): boolean {
  return !!game.install?.compiled || !!action(v, "play")?.done;
}

/**
 * What Rebuild runs: the build from scratch where this platform builds, else (Android, which plays
 * the game its APK carries) the levels read from the disc again and checked. Null when it cannot run,
 * and when the game's program is not there with nothing to build it (missingProgram): reading the
 * levels again would leave Play just as blocked, and Rebuild would be offered again, forever.
 */
export function rebuildSteps(v: VersionView): ActionView[] | null {
  const builds = [action(v, "port-rebuild"), action(v, "port-build")].filter((a) => a !== null);

  if (builds.length) {
    const build = builds.find((a) => a.runnable);

    return build ? [build] : null;
  }

  if (missingProgram(v)) return null;
  const levels = action(v, "port-levels");
  const check = action(v, "port-levels-check");
  const part = action(v, "port-part");

  return levels?.runnable
    ? [...(part?.runnable ? [part] : []), levels, ...(check ? [check] : [])]
    : null;
}

/**
 * What the "an update is ready" notice runs for a game built by an older OpenRAC: the build from
 * scratch (port-rebuild), or with the Incremental builds setting (developers) the incremental one
 * (port-build), unless the build folder is unusable (VersionView.portCleanReason: no stamp from
 * OpenRAC's build, another OpenRAC version), when it is still from scratch and says why. Null when
 * neither can run.
 */
export function updateStep(
  v: VersionView,
  incremental: boolean,
): { action: ActionView; incremental: boolean; cleanBecause: string | null } | null {
  const full = action(v, "port-rebuild");
  const build = action(v, "port-build");
  const usable = (a: ActionView | null): a is ActionView => !!a?.thisPlatform && a.runnable;
  const cleanBecause = incremental && v.portCleanReason && usable(full) ? v.portCleanReason : null;

  if (incremental && !cleanBecause && usable(build))
    return { action: build, incremental: true, cleanBecause: null };

  return usable(full) ? { action: full, incremental: false, cleanBecause } : null;
}

export function playerState(game: GameView, v: VersionView): PlayerState {
  const play = action(v, "play");
  const build = action(v, "port-build");
  const levels = action(v, "port-levels");
  const check = action(v, "port-levels-check");
  /** A copy that carries the game built without the disc (an installer's Up Your Arsenal): its code
   *  still in assembly, translated from the disc and compiled on this machine (tools/asm_part.py),
   *  as a checkout's Build the game does with the whole game. */
  const part = action(v, "port-part");
  /** The disc's files the game reads (tools/extractor.py writes them and their sector map): a
   *  set-up made before the game read them has only the image. */
  const files = action(v, "disc-files");
  const setUp = game.install?.extracted ?? null;
  const other =
    setUp && setUp.version !== v.key
      ? (game.versions.find((o) => o.key === setUp.version) ?? null)
      : null;
  const installing = jobs.list.find((j) => j.actionId === `install:${v.game}` && live(j)) ?? null;
  const base = { primary: false, disabled: false, job: null as Job | null };
  /** Android: a game whose Play the APK leaves out, as it carries no library for it. */
  const notInApp =
    onAndroid && !play && v.actions.some((a) => a.id === "play" && a.state !== "planned");
  const noBuildHint = `This app does not carry ${game.title}: an APK built with it (tools/build_android.py) builds it from your disc.`;

  if (installing) {
    return {
      ...base,
      kind: "installing",
      label: installing.state === "queued" ? "Waiting…" : "Stop",
      icon: "x",
      hint: phaseLabel(installing),
      job: installing,
      status: "Setting up…",
      tone: "warn",
    };
  }

  if (onIOS && !play) {
    return {
      ...base,
      kind: "unavailable",
      label: "Not available on iOS",
      icon: "play",
      hint: "This iOS version does not include an engine for this game.",
      disabled: true,
      status: "Not available on iOS",
      tone: "info",
    };
  }

  if (!setUp) {
    const planned = !play || play.state === "planned";
    const found = foundDisc(v.game);

    return {
      ...base,
      kind: "set-up",
      label: found ? "Setup" : "Setup from your disc",
      icon: "disc",
      hint: notInApp
        ? `${noBuildHint} You can run Setup now.`
        : planned
          ? "Not playable yet. You can run Setup now, so it is ready later."
          : found
            ? `${found.inFolder ? "Found in your games folder" : "Your disc image"}: ${fileName(found.path)}`
            : "Choose the image (.iso or .chd) of your own disc. OpenRAC never downloads a game.",
      primary: !planned,
      status: planned ? "Not playable yet" : "No setup yet",
      tone: planned ? "info" : "warn",
    };
  }

  if (!play || play.state === "planned") {
    return {
      ...base,
      kind: "unavailable",
      label: "Not playable yet",
      icon: "play",
      hint: "Setup done. The PC port is not ready yet.",
      disabled: true,
      status: "Not playable yet",
      tone: "info",
    };
  }

  if (notInApp) {
    return {
      ...base,
      kind: "unavailable",
      label: "Not playable here yet",
      icon: "play",
      hint: noBuildHint,
      disabled: true,
      status: "Not playable here yet",
      tone: "info",
    };
  }

  // OpenRAC: Commando: another disc set up is said, and Setup from the right one is offered.
  if (other && onlyDisc(v.game)) {
    return {
      ...base,
      kind: "set-up",
      label: "Setup from your NTSC-U disc",
      icon: "disc",
      hint: `${COMMANDO.name} needs the NTSC-U v1.01 disc. The setup here is from another one.`,
      primary: true,
      status: "Wrong disc",
      tone: "warn",
    };
  }

  if (other) {
    return {
      ...base,
      kind: "other-disc",
      label: "Play",
      icon: "play",
      // Only a developer view shows another version than the disc's (playerVersion picks the
      // disc's): no region words, which a player never needs.
      hint: "Setup is from another disc. Run Setup from this one to play it.",
      disabled: true,
      status: "Setup from another disc",
      tone: "info",
    };
  }

  if (
    onAndroid &&
    app.game?.running &&
    (!app.game.library || app.game.library.startsWith(`openrac-${v.game}`))
  ) {
    return {
      ...base,
      kind: "return",
      label: "Return to game",
      icon: "play",
      hint: "The game is running. It waits where you left it while the launcher is open.",
      primary: true,
      status: "Running",
      tone: "ok",
    };
  }

  const playing = jobOf(v, PLAY_ACTIONS);

  if (playing) {
    return {
      ...base,
      kind: "playing",
      label: playing.state === "queued" ? "Waiting…" : "Stop the game",
      icon: "x",
      hint: phaseLabel(playing),
      job: playing,
      status: "Running",
      tone: "ok",
    };
  }

  const building = jobOf(v, [
    "disc-files",
    "port-build",
    "port-rebuild",
    "port-part",
    "port-levels",
    "port-levels-check",
    ...MOD_DISC_STEPS.map((s) => s.id),
    MOD_MODELS,
  ]);

  if (building) {
    return {
      ...base,
      kind: "building",
      label: building.state === "queued" ? "Waiting…" : "Stop",
      icon: "x",
      hint: phaseLabel(building),
      job: building,
      status:
        building.actionId === "port-part" ||
        (building.actionId.startsWith("port-") && building.actionId.endsWith("build"))
          ? "Building…"
          : "Getting ready…",
      tone: "warn",
    };
  }

  // OpenRAC: Commando: all three discs, or no Play, and what is missing said.
  const discsMissing = commandoMissingDiscs(game, v);

  if (discsMissing) {
    return {
      ...base,
      kind: "blocked",
      label: "Play",
      icon: "play",
      hint: discsMissing,
      disabled: true,
      status: "Disc missing",
      tone: "warn",
    };
  }

  // OpenRAC: Commando: the discs' pieces are still to read or the models to build, also when Play
  // could start without them (a build of the models cut short after the armour pieces Play waits
  // for): half done is not ready. Not after the builder failed in this run: Play is offered then.
  const commandoToDo =
    COMMANDO.on &&
    v.key === COMMANDO.versionKey &&
    play.done &&
    !(play.runnable && modelsFailed.has(v.key)) &&
    [...MOD_DISC_STEPS.map((s) => s.id), MOD_MODELS].some((id) => {
      const step = action(v, id);

      return !!step && !step.done;
    });

  if (play.runnable && !commandoToDo) {
    // Play never builds: an outdated game is recommended a rebuild, in a notice on its page.
    return {
      ...base,
      kind: "play",
      label: "Play",
      icon: "play",
      hint: "",
      primary: true,
      status: "Ready to play",
      tone: "ok",
    };
  }

  if (files?.runnable && !files.done) {
    return {
      ...base,
      kind: "levels",
      label: "Unpack and play",
      icon: "disc",
      hint: "Writes your disc's data out as the files the game reads, then gets the rest ready and starts it. A few minutes and about as much space as the disc, once.",
      primary: true,
      status: "Needs the disc's files",
      tone: "warn",
    };
  }

  if (part?.runnable && !part.done) {
    return {
      ...base,
      kind: "build",
      label: "Build and play",
      icon: "build",
      hint: "Makes the game's code that is still in assembly from your disc and compiles it on this device (nothing is downloaded), reads its levels, then starts it. A few minutes, the first time only.",
      primary: true,
      status: "Needs building",
      tone: "warn",
    };
  }

  // OpenRAC: Commando: one press does it all, levels included (after an update too), and the line
  // under the button says how long.
  // Not "update the launcher": a newer one may not have it either, and players reported that as a bug.
  const commandoStep: PlayerState = {
    ...base,
    kind: "levels",
    label: "Get ready and play",
    icon: "disc",
    hint: "Reads your discs and builds the mod's models for this version, then starts the game. 20 to 45 minutes, once. Your saves are kept.",
    showHint: true,
    primary: true,
    status: "Needs getting ready",
    tone: "warn",
  };

  if (commandoToDo) return commandoStep;

  // The levels are ready when the game itself has read every one of them (the check's stamp),
  // not when their folder is there: an export cut short was a black world behind the HUD.
  if (play.done && levelsNeeded(levels, check)) {
    const read = !!levels?.done;

    return {
      ...base,
      kind: "levels",
      label: read ? "Check and play" : "Get levels and play",
      icon: "disc",
      hint: read
        ? "Makes sure every level was read from your disc whole (reading them again if not), then starts the game. A few seconds."
        : "Reads the levels from your disc so the game can draw them, then starts the game. About half a minute and 1 GB, once.",
      primary: true,
      status: "Needs its levels",
      tone: "warn",
    };
  }

  if (build?.runnable && !play.done) {
    return {
      ...base,
      kind: "build",
      label: "Build and play",
      icon: "build",
      hint: "Makes the game for this computer from OpenRAC's code and your disc, reads its levels from your disc, then starts it. A few minutes, the first time only.",
      primary: true,
      status: "Needs building",
      tone: "warn",
    };
  }

  if (!isBuilt(game, v) && rebuildSteps(v)) {
    return {
      ...base,
      kind: "rebuild",
      label: "Rebuild",
      icon: "build",
      hint: "Makes the game again from the start, so it can be played. Your saves are kept.",
      primary: true,
      status: "Needs rebuilding",
      tone: "warn",
    };
  }

  if (COMMANDO.on && v.key === COMMANDO.versionKey) return commandoStep;

  if (missingProgram(v)) {
    return {
      ...base,
      kind: "blocked",
      label: "Not ready",
      icon: "play",
      hint: "This game is not ready on this device yet. This is on purpose, not a bug, so there is no need to report it.",
      disabled: true,
      status: "Not ready",
      tone: "warn",
    };
  }

  const needs = play.blockers.map((b) => b.replace(/^needs /, "")).join(", ");

  return {
    ...base,
    kind: "blocked",
    label: "Play",
    icon: "play",
    hint: needs ? `Not ready: it needs ${needs}.` : "Not ready yet.",
    disabled: true,
    status: "Not ready",
    tone: "warn",
  };
}

/** Something of the levels is still to do: reading them, or (where the version has it) the check. */
function levelsNeeded(levels: ActionView | null, check: ActionView | null): boolean {
  if (levels?.runnable && !levels.done) return true;

  return !!check && !check.done && (check.runnable || !!levels?.runnable);
}

const freshVersion = (v: VersionView) =>
  app.library?.games.flatMap((g) => g.versions).find((x) => x.key === v.key) ?? v;

/** The versions whose visibility could not be added: not tried again until the launcher starts again. */
// Not shown, so not reactive.
// eslint-disable-next-line svelte/prefer-svelte-reactivity
const noVisibility = new Set<string>();

/**
 * Levels read before OpenRAC kept the game's record of what each spot can see get it added
 * (port-levels-visibility: a few seconds, once), so the game draws only what can be seen. Playing
 * does not need it: when it fails the game draws everything in view, as before.
 */
async function addVisibility(v: VersionView): Promise<void> {
  const add = action(freshVersion(v), "port-levels-visibility");

  if (!add?.runnable || add.done || noVisibility.has(v.key)) return;
  if (!(await runChain({ kind: "version", key: v.key }, [add]))) noVisibility.add(v.key);
  await refresh();
}

/**
 * Everything playing still needs, in order: the game built for this computer if it is not built
 * yet, then the levels read and checked (prepareLevels). A game already built is not built again
 * here: only Rebuild now, in the update notice, or Rebuild the game, in the menu, does that. True
 * when the game can be played.
 */
export async function prepare(v: VersionView): Promise<boolean> {
  // A press tries the mod's models again, also after a failure in this run.
  modelsFailed.delete(v.key);
  const scope = { kind: "version" as const, key: v.key };
  // The disc's files first: the game reads them, never the image (a set-up made before has none).
  const files = action(v, "disc-files");

  if (files?.runnable && !files.done) {
    if (!(await runChain(scope, [files]))) return false;
    await refresh();
  }

  const build = action(freshVersion(v), "port-build");

  if (build?.runnable && !action(v, "play")?.done) {
    if (!(await runChain(scope, [build]))) return false;
    await refresh();
  }

  const part = action(freshVersion(v), "port-part");

  if (part?.runnable && !part.done) {
    if (!(await runChain(scope, [part]))) return false;
    await refresh();
  }

  const now = freshVersion(v);
  // Levels only when Play waits for them: a game that reads none starts as it is, and is not held
  // up by minutes of reading levels it does not draw. A game with no level check (Going
  // Commando's) waits for the export alone, so prepareLevels reads it and no more.
  const waits = !action(now, "play")?.runnable;

  if (
    waits &&
    levelsNeeded(action(now, "port-levels"), action(now, "port-levels-check")) &&
    !(await prepareLevels(now))
  ) {
    return false;
  }

  await prepareCommando(v);
  const start = action(freshVersion(v), "play");

  if (!start?.runnable) sayNotReady(start);

  return !!start?.runnable;
}

/**
 * OpenRAC: Commando: the words that say which disc is missing, or null when all three are known
 * (or this is not its game). An extra disc whose data was already read counts as there: the
 * player may have moved the image since. Not Deadlocked's while the models are still to build
 * (a new version of the mod): the model builder reads its image too.
 */
export function commandoMissingDiscs(game: GameView, v: VersionView): string | null {
  if (!COMMANDO.on || v.key !== COMMANDO.versionKey) return null;
  const setUp = game.install?.extracted?.version === v.key;
  const models = action(v, MOD_MODELS);
  const toBuild = !!models && !models.done;
  const slots = discSlots(
    setUp ? (game.install?.dir ?? "set up") : (foundDisc(v.game)?.path ?? null),
  ).map((slot) => {
    const step = MOD_DISC_STEPS.find((s) => s.key === slot.key);

    const enough = !!step && action(v, step.id)?.done && !(step.id === "mod-dl" && toBuild);

    return !slot.path && enough ? { ...slot, path: "(read)" } : slot;
  });

  // English: it goes under the main button, on a page that is English (the discs panel has its own).
  return missingMessage(slots, "en");
}

/** The versions whose mod's models failed to build in this run of the launcher: tried once, not at
 *  every Play (the builder that cannot start, a Python without numpy, would fail the same way). */
// Not shown, so not reactive.
// eslint-disable-next-line svelte/prefer-svelte-reactivity
const modelsFailed = new Set<string>();

/** The last run of step ID ended badly by itself: not one the player stopped, nor one that never
 *  started (the launcher has said why). */
function failedItself(id: string): boolean {
  const last = jobs.list.findLast((j) => j.actionId === id);

  return last?.state === "failed" && last.id !== null;
}

/**
 * OpenRAC: Commando, after the levels: the mod it carries installed in the game's set-up folder
 * (lib/commando.ts), then its models built from the levels (the mod-models step). Neither ever
 * stops Play: a mod that cannot be installed is said, and models that cannot be built are the
 * game's own.
 */
async function prepareCommando(v: VersionView): Promise<void> {
  if (!COMMANDO.on || v.key !== COMMANDO.versionKey || !app.config?.root) return;

  try {
    await ensureCommandoMod(app.config.root);
  } catch (e) {
    toast(`${COMMANDO.mod.name} could not be installed: ${String(e)}`, "error");

    return;
  }

  await refresh();
  const scope = { kind: "version" as const, key: v.key };

  // Up Your Arsenal's and Deadlocked's discs are required: each is read into the data folder, and
  // a disc that cannot be read stops here with its name (never a mod without its armour pieces).
  for (const step of MOD_DISC_STEPS) {
    const read = action(freshVersion(v), step.id);

    if (!read?.runnable || read.done) continue;

    if (!(await runChain(scope, [read]))) {
      if (!failedItself(step.id)) return;
      const title = discSlots(null).find((s) => s.key === step.key)?.title.en ?? step.key;

      toast(
        `Could not read the ${title} disc. Check that it is the right image; Activity has the log.`,
        "error",
      );

      return;
    }

    await refresh();
  }

  const models = action(freshVersion(v), MOD_MODELS);

  if (!models?.runnable || models.done || modelsFailed.has(v.key)) return;

  if (!(await runChain(scope, [models]))) {
    if (!failedItself(MOD_MODELS)) return;
    modelsFailed.add(v.key);
    await refresh();
    // A model that failed never keeps the game from starting: it is the game's own (the builder leaves
    // its list all the same, which is what Play waits for). Without the list, nothing was built.
    toast(
      action(freshVersion(v), MOD_MODELS)?.done
        ? "Some of the mod's models could not be built, so the game uses its own for those. You can play; Activity has the log."
        : "The mod's models could not be built. Press the button to try again; Activity has the log.",
      "error",
    );
  }

  await refresh();
}

/** Play was asked for and cannot start: what it waits for is said, so that a press never does nothing
 *  without a word. */
function sayNotReady(start: ActionView | null): void {
  const needs = start?.blockers.map((b) => b.replace(/^needs /, "")).join(", ");

  toast(
    needs ? `The game is not ready: it needs ${needs}.` : "The game is not ready yet.",
    "error",
  );
}

/**
 * Reads the levels from the disc if that is still to do, then has the game check them. Levels that
 * are there but fail the check are read again, once, and checked again: a player is not left
 * with a button that fails the same way each time.
 */
async function prepareLevels(v: VersionView): Promise<boolean> {
  const scope = { kind: "version" as const, key: v.key };
  const fresh = () => freshVersion(v);
  const levels = action(v, "port-levels");
  const check = action(v, "port-levels-check");

  if (!check) {
    const ok = !!levels && (await runChain(scope, [levels]));

    await refresh();

    return ok;
  }

  if (levels && !levels.done && !(await runChain(scope, [levels]))) return false;
  await refresh();
  await addVisibility(v);
  let again = action(fresh(), "port-levels-check");

  if (again && (await runChain(scope, [again]))) {
    await refresh();

    return true;
  }

  // The check named levels it cannot draw: read them all again, in the old ones' place.
  const reread = action(fresh(), "port-levels");

  if (!reread?.runnable) return false;
  // Levels read by an older version of OpenRAC fail the check too (a newer game reads a newer format).
  toast(
    "Your levels need reading again (an older version read them, or some are incomplete). Reading them from your disc…",
  );
  if (!(await runChain(scope, [reread]))) return false;
  await refresh();
  again = action(fresh(), "port-levels-check");
  const ok = !!again && (await runChain(scope, [again]));

  await refresh();
  // It takes the place of the check's own failure toast: one message, not two.
  if (!ok)
    toast(
      "The levels still cannot be drawn: see Activity for which, and why.",
      "error",
      undefined,
      undefined,
      {
        key: failedKey("port-levels-check", v.key),
      },
    );

  return ok;
}

/** Does what the main button says. */
/** The versions whose main button has been pressed and whose request is still going (getting the
 *  game ready, then starting it): a second press waits on nothing and starts nothing. */
// Not shown, so not reactive.
// eslint-disable-next-line svelte/prefer-svelte-reactivity
const acting = new Set<string>();

export async function playerAct(v: VersionView, state: PlayerState): Promise<void> {
  if (state.job) {
    await cancel(state.job);

    return;
  }

  if (acting.has(v.key)) return;
  acting.add(v.key);

  try {
    await act(v, state);
  } finally {
    acting.delete(v.key);
  }
}

async function act(v: VersionView, state: PlayerState): Promise<void> {
  if (state.kind === "return") {
    await gameWindow(false);

    return;
  }

  if (state.kind === "set-up") {
    await setUp(v.game, v.title, foundDisc(v.game)?.path);

    return;
  }

  if (state.kind === "build" || state.kind === "levels") {
    // One press gets the game ready (the build, then its levels) and starts it. A game that warns
    // before it starts (actions.json `warning`) asks first, before minutes of building.
    const scope = { kind: "version" as const, key: v.key };
    const start = action(v, "play");

    if (start && !(await acceptWarning(scope, start, true))) return;

    try {
      if (await prepare(v)) await play(v);
    } finally {
      forgetWarning(scope, "play");
    }

    return;
  }

  if (state.kind === "rebuild") {
    await rebuild(v);

    return;
  }

  if (state.kind !== "play") return;
  await addVisibility(v);
  await prepareCommando(v);
  await play(v);
}

/** Rebuilds the version (rebuildSteps), on demand or when it is not built. True when every step ran. */
export async function rebuild(v: VersionView): Promise<boolean> {
  const steps = rebuildSteps(v);

  if (!steps) return false;
  const ok = await runChain({ kind: "version", key: v.key }, steps);

  await refresh();

  return ok;
}

/** Starts the version, its disc spinning meanwhile on Android (showLaunch). With the Mods switch under
 *  Play on (config.playWithMods), the mods the Mods tab switched on come too: the packed levels
 *  and the packs that are on are put together first (overrides-stack), then the game starts with
 *  them and its gameplay mods (play-edited). A version without those actions plays as it is, its
 *  gameplay mods following the switch (actions.rs). */
async function play(v: VersionView): Promise<void> {
  const fresh = freshVersion(v);
  const start = action(fresh, "play");

  if (!start?.runnable) {
    sayNotReady(start);

    return;
  }

  // Mods load: they are brought up to date first (lib/modAutoUpdate), never holding Play long.
  // (Not OpenRAC: Commando's: its one mod comes with it, and no mod index is asked.)
  if (app.config?.playWithMods && !COMMANDO.on) {
    await beforePlay(v.key);
  }

  showLaunch(v.game, v.title);
  const modded = app.config?.playWithMods ? action(fresh, "play-edited") : undefined;

  if (modded?.runnable) {
    const stack = action(fresh, "overrides-stack");

    await runChain({ kind: "version", key: v.key }, stack ? [stack, modded] : [modded]);

    return;
  }

  await run({ kind: "version", key: v.key }, start);
}

/** Whether a version has a port to play (its Play is not only planned). */
export function hasPort(v: VersionView | null): boolean {
  return v?.actions.some((a) => a.id === "play" && a.state !== "planned") ?? false;
}

/** What Play warns of before it starts (actions.json `warning`), on this platform; null for none. */
export function playWarning(v: VersionView | null): string | null {
  return v?.actions.find((a) => a.id === "play" && a.thisPlatform)?.warning ?? null;
}

/** Whether the next step can be taken from beside a disc: on Android the game's page has no
 *  button for it, so every step shows there, a game not playable yet's set-up too. */
export function offersStep(next: PlayerState | null): boolean {
  return !!next && !next.disabled && next.kind !== "installing";
}
