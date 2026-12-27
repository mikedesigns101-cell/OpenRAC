import { describe, expect, it } from "vitest";

import { commandoConfig, inEnglish } from "./commando";
import type { Config } from "./generated/Config";
import type { PluginSetting } from "./generated/PluginSetting";

/** A config with only what commandoConfig reads. */
function config(fields: Partial<Config>): Config {
  return {
    playWithMods: true,
    discordRpc: false,
    developer: false,
    installDir: "C:\\Games\\OpenRAC Commando",
    saveDir: null,
    theme: "commando",
    ...fields,
  } as Config;
}

describe("commandoConfig", () => {
  it("keeps the saves in <install folder>\\saves", () => {
    expect(commandoConfig(config({}))?.saveDir).toBe("C:\\Games\\OpenRAC Commando\\saves");
  });

  it("moves 0.1.0's <install folder>\\memcard, which the launcher moves away at start", () => {
    const old = config({ saveDir: "C:\\Games\\OpenRAC Commando\\memcard" });

    expect(commandoConfig(old)?.saveDir).toBe("C:\\Games\\OpenRAC Commando\\saves");
  });

  it("puts Commando Protocol's theme in place of OpenRAC's, and keeps another one", () => {
    expect(commandoConfig(config({ theme: "openrac", saveDir: "D:\\Saves" }))?.theme).toBe(
      "commando",
    );
    expect(commandoConfig(config({ theme: "nord", saveDir: "D:\\Saves" }))).toBeNull();
  });

  it("keeps a folder the player chose", () => {
    expect(commandoConfig(config({ saveDir: "D:\\Saves" }))).toBeNull();
  });
});

describe("inEnglish", () => {
  const wheel: PluginSetting = {
    key: "weapon_wheel",
    name: "Weapon wheel / Ruleta de armas",
    type: "choice",
    default: "game",
    value: "game",
    section: "Test / Debug",
    description: "PS2 style only. / Solo con el estilo PS2.",
    choices: [
      { value: "game", name: "Game / Del juego" },
      { value: "50", name: "50 %" },
    ],
  };

  it("shows the carried mod's settings in one language, their headings as they are", () => {
    const shown = inEnglish("commando-protocol", wheel);

    expect(shown.name).toBe("Weapon wheel");
    expect(shown.description).toBe("PS2 style only.");
    expect(shown.choices).toEqual([
      { value: "game", name: "Game" },
      { value: "50", name: "50 %" },
    ]);
    expect(shown.section).toBe("Test / Debug");
  });

  it("leaves another mod's texts alone", () => {
    expect(inEnglish("another-mod", wheel)).toBe(wheel);
  });
});
