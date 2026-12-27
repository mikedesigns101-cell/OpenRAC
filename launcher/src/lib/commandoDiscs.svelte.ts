// OpenRAC: Commando needs three discs (18-12): Going Commando, Up Your Arsenal and
// Deadlocked, all NTSC-U. The armour pieces of the mod are built from the player's own copies of
// the last two (core/src/commando_discs.rs); without any of the three, Play is blocked and says
// which one is missing. The words are English, with Spanish as an option (the language chip on the
// discs panel; the only part of the app that has it).

import { api, type ExtraDisc } from "./api";
import { app, toast } from "./app.svelte";
import { COMMANDO_REPO } from "./releaseNotes";

export type DiscLang = "en" | "es";

// This panel's language: English unless the player picks Spanish on it. The key is the one earlier
// versions kept it under.
const LANG_KEY = "commando-notes-lang";

function keptLang(): DiscLang {
  try {
    return localStorage.getItem(LANG_KEY) === "es" ? "es" : "en";
  } catch {
    return "en";
  }
}

const chosen = $state({ lang: keptLang() });

export const discLang = {
  get value(): DiscLang {
    return chosen.lang;
  },
};

export function setDiscLang(lang: DiscLang): void {
  chosen.lang = lang;

  try {
    localStorage.setItem(LANG_KEY, lang);
  } catch {
    // Not kept: English again at the next start.
  }
}

/** One of the three discs, as the page shows it. `path` is null while it is missing. */
export interface DiscSlot {
  /** `rac2/ntsc`, `rac3/ntsc`, `rac4/ntsc`. */
  key: string;
  title: { readonly en: string; readonly es: string };
  serial: string;
  path: string | null;
  /** Going Commando's: set up by the launcher's own Setup; the other two are chosen here. */
  setUpByLauncher: boolean;
}

const TITLES = {
  "rac2/ntsc": {
    en: "Ratchet & Clank: Going Commando (NTSC-U, v1.01)",
    es: "Ratchet & Clank 2: Going Commando (NTSC-U, v1.01)",
  },
  "rac3/ntsc": {
    en: "Ratchet & Clank: Up Your Arsenal (NTSC-U)",
    es: "Ratchet & Clank 3: Up Your Arsenal (NTSC-U)",
  },
  "rac4/ntsc": { en: "Ratchet: Deadlocked (NTSC-U)", es: "Ratchet: Deadlocked (NTSC-U)" },
} as const;

const SERIALS = {
  "rac2/ntsc": "SCUS_972.68",
  "rac3/ntsc": "SCUS_973.53",
  "rac4/ntsc": "SCUS_974.65",
} as const;

/** The three discs: Going Commando's from `rac2Path` (its set-up or the image found), the others
 *  from the scan of the games folder and the images chosen. */
export function discSlots(
  rac2Path: string | null,
  extras: ExtraDisc[] = app.extraDiscs,
): DiscSlot[] {
  const extra = (key: "rac3/ntsc" | "rac4/ntsc"): DiscSlot => ({
    key,
    title: TITLES[key],
    serial: SERIALS[key],
    path: extras.find((d) => d.key === key)?.path ?? null,
    setUpByLauncher: false,
  });

  return [
    {
      key: "rac2/ntsc",
      title: TITLES["rac2/ntsc"],
      serial: SERIALS["rac2/ntsc"],
      path: rac2Path,
      setUpByLauncher: true,
    },
    extra("rac3/ntsc"),
    extra("rac4/ntsc"),
  ];
}

/** Why Play is blocked: the discs that are missing, in the player's language; null when all three
 *  are there. */
export function missingMessage(slots: DiscSlot[], lang: DiscLang = discLang.value): string | null {
  const missing = slots.filter((s) => !s.path);

  if (!missing.length) return null;
  const names = missing.map((s) => s.title[lang]).join(lang === "es" ? " y " : " and ");

  const one = missing.length === 1;

  return lang === "es"
    ? `No se puede jugar: ${one ? "falta el disco" : "faltan los discos"} de ${names}. OpenRAC: Commando necesita los tres discos (Going Commando, Up Your Arsenal y Deadlocked, NTSC-U).`
    : `Cannot play: the ${names} ${one ? "disc is" : "discs are"} missing. OpenRAC: Commando needs all three discs (Going Commando, Up Your Arsenal and Deadlocked, NTSC-U).`;
}

/** What a player who had an earlier version needs to know when Play is blocked: since 0.3.0 the two
 *  other discs are required too. Earlier versions played with Going Commando's alone. */
export const UPDATER_NOTE = {
  en: "Updating from an earlier version? It played with Going Commando alone. This one also needs your own Up Your Arsenal and Deadlocked discs, because the mod's new weapons and armour are built from them on your computer. Choose both .iso files below. Your saves and settings are kept.",
  es: "¿Vienes de una versión anterior? Bastaba con Going Commando. Esta necesita además tus discos de Up Your Arsenal y Deadlocked, porque las armas y armaduras nuevas del mod se construyen con ellos en tu ordenador. Elige las dos imágenes .iso aquí abajo. Tus partidas y ajustes se conservan.",
} as const;

/** The last version that played with Going Commando's disc alone, on GitHub: the way back for a
 *  player who updated without the other two discs (nothing in the launcher goes back by itself;
 *  running that installer over this one does, and saves and settings stay). */
export const GO_BACK_URL = `https://github.com/${COMMANDO_REPO}/releases/tag/v0.2.16`;

export const GO_BACK = {
  en: {
    text: "Don't have those discs? You can go back to 0.2.16, which plays with Going Commando alone: download it, close this app and run it. Your saves and settings stay.",
    button: "Download 0.2.16",
  },
  es: {
    text: "¿No tienes esos discos? Puedes volver a la 0.2.16, que funciona solo con Going Commando: descárgala, cierra esta aplicación y ejecútala. Tus partidas y ajustes se conservan.",
    button: "Descargar la 0.2.16",
  },
} as const;

/** Whether UPDATER_NOTE is shown: the game is set up (someone has played here, or is half way) and
 *  one of the two other discs is missing. */
export function showUpdaterNote(setUp: boolean, slots: DiscSlot[]): boolean {
  return setUp && slots.some((s) => !s.setUpByLauncher && !s.path);
}

/** What the core's code for a refused image says (commando_set_disc). */
export function refusedMessage(
  code: string,
  slot: DiscSlot,
  lang: DiscLang = discLang.value,
): string {
  const title = slot.title[lang];

  if (code === "not-iso") {
    return lang === "es"
      ? `Elige la imagen .iso del disco de ${title}.`
      : `Choose the .iso image of the ${title} disc.`;
  }

  if (code === "unreadable") {
    return lang === "es"
      ? `Ese fichero no es una imagen de disco de PlayStation 2 legible. Hace falta el disco de ${title}.`
      : `That file is not a readable PlayStation 2 disc image. The ${title} disc is needed.`;
  }

  if (code.startsWith("wrong:")) {
    const serial = code.slice("wrong:".length);

    return lang === "es"
      ? `Ese disco no vale: es otro juego u otra región (${serial}). Hace falta el de ${title}, ${slot.serial}.`
      : `That is not the right disc: it is another game or another region (${serial}). The ${title} disc, ${slot.serial}, is needed.`;
  }

  return code;
}

/** Asks the player for the image of one of the extra discs and remembers it when it is the right
 *  disc; says why when it is not. True when it was taken. */
export async function chooseExtraDisc(slot: DiscSlot, image: string | null): Promise<boolean> {
  if (!image) return false;

  try {
    app.extraDiscs = await api.commandoSetDisc(slot.key, image);

    return true;
  } catch (e) {
    toast(refusedMessage(typeof e === "string" ? e : String(e), slot), "error");

    return false;
  }
}
