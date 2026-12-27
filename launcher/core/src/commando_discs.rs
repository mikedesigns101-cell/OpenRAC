//! OpenRAC: Commando needs THREE discs (18-12): Going Commando (the game the launcher sets
//! up), and Up Your Arsenal and Deadlocked, whose armour pieces the mod's model builder reads from
//! the player's own copies, as the Model Swap Framework does. Without them the game does not start.
//! Nothing of them is ever carried or distributed.
//!
//! Going Commando's disc goes the way every game's does (set-up, `discs.rs`). The other two are kept
//! here: each one's image is remembered in the settings (`disc_images`, by version, as
//! `disc_choice::remember` does), found in the games folder or chosen by hand, and only an image
//! whose boot serial is the right one counts. The launcher's steps read them through the
//! `{disc_rac3}` and `{disc_dl}` placeholders (actions.rs).

use std::path::{Path, PathBuf};

use serde::Serialize;

use crate::config::Config;
use crate::discs::{self, FoundDisc};

/// A disc this launcher needs besides Going Commando's.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Required {
    /// The catalogue's version key, and the key of `disc_images`.
    pub key: &'static str,
    /// The serial its boot executable has (`SYSTEM.CNF`).
    pub serial: &'static str,
    pub title: &'static str,
}

/// Up Your Arsenal (NTSC-U) and Deadlocked (NTSC-U): the discs the armour pieces come from.
pub const EXTRA: [Required; 2] = [
    Required { key: "rac3/ntsc", serial: "SCUS_973.53", title: "Ratchet & Clank: Up Your Arsenal (NTSC-U)" },
    Required { key: "rac4/ntsc", serial: "SCUS_974.65", title: "Ratchet: Deadlocked (NTSC-U)" },
];

/// One of the extra discs as the page shows it.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, ts_rs::TS)]
#[serde(rename_all = "camelCase")]
pub struct ExtraDisc {
    pub key: String,
    pub title: String,
    pub serial: String,
    /// The image, when it is there and is this disc.
    pub path: Option<PathBuf>,
}

fn is_iso(path: &Path) -> bool {
    path.extension().is_some_and(|e| e.eq_ignore_ascii_case("iso"))
}

fn required(key: &str) -> Option<&'static Required> {
    EXTRA.iter().find(|r| r.key == key)
}

/// The image of the extra disc `key` (`rac3/ntsc`), when the settings remember one that is still
/// there and still that disc.
pub fn image(config: &Config, key: &str) -> Option<PathBuf> {
    let need = required(key)?;
    let path = config.disc_images.get(key)?;
    (path.is_file() && is_iso(path) && discs::serial_of(path).as_deref() == Some(need.serial)).then(|| path.clone())
}

/// Remembers the images of the extra discs that the games folder holds (`found`) and the settings
/// do not know yet. True when something was added: the caller saves the settings.
pub fn adopt(config: &mut Config, found: &[FoundDisc]) -> bool {
    let mut changed = false;
    for need in &EXTRA {
        if image(config, need.key).is_some() {
            continue;
        }
        if let Some(disc) = found.iter().find(|f| f.version == need.key && f.serial == need.serial && is_iso(&f.path)) {
            config.disc_images.insert(need.key.to_string(), disc.path.clone());
            changed = true;
        }
    }
    changed
}

/// Remembers `path` as the image of the extra disc `key`. The error is a code the page words:
/// `not-iso` (only .iso images are read), `unreadable` (not a PlayStation 2 disc image), or
/// `wrong:<serial>` (a disc, but another: its serial).
pub fn set_image(config: &mut Config, key: &str, path: &Path) -> Result<(), String> {
    let need = required(key).ok_or_else(|| format!("no such disc: {key}"))?;
    if !is_iso(path) {
        return Err("not-iso".into());
    }
    match discs::serial_of(path) {
        None => Err("unreadable".into()),
        Some(serial) if serial != need.serial => Err(format!("wrong:{serial}")),
        Some(_) => {
            let path = std::fs::canonicalize(path).unwrap_or_else(|_| path.to_path_buf());
            config.disc_images.insert(key.to_string(), crate::detect::plain(&path));
            Ok(())
        }
    }
}

/// The extra discs and which of them the launcher has.
pub fn status(config: &Config) -> Vec<ExtraDisc> {
    EXTRA
        .iter()
        .map(|r| ExtraDisc {
            key: r.key.to_string(),
            title: r.title.to_string(),
            serial: r.serial.to_string(),
            path: image(config, r.key),
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn found(version: &str, serial: &str, path: &Path) -> FoundDisc {
        FoundDisc {
            path: path.to_path_buf(),
            serial: serial.into(),
            game: version.split('/').next().unwrap().into(),
            version: version.into(),
            title: String::new(),
            region: "NTSC-U".into(),
        }
    }

    #[test]
    fn a_disc_that_is_not_there_or_not_the_right_one_does_not_count() {
        let tmp = tempfile::tempdir().unwrap();
        let mut config = Config::default();
        assert!(status(&config).iter().all(|d| d.path.is_none()));
        // A file that is no disc.
        let fake = tmp.path().join("rac3.iso");
        std::fs::write(&fake, b"not a disc").unwrap();
        assert_eq!(set_image(&mut config, "rac3/ntsc", &fake), Err("unreadable".into()));
        assert_eq!(set_image(&mut config, "rac3/ntsc", &tmp.path().join("rac3.chd")), Err("not-iso".into()));
        assert!(set_image(&mut config, "rac9/ntsc", &fake).is_err());
        // A remembered image that is no disc is not offered either.
        config.disc_images.insert("rac3/ntsc".into(), fake.clone());
        config.disc_images.insert("rac4/ntsc".into(), tmp.path().join("gone.iso"));
        assert!(status(&config).iter().all(|d| d.path.is_none()));
    }

    #[test]
    fn adopting_takes_only_the_extra_discs_of_the_right_serial() {
        let mut config = Config::default();
        let missing = Path::new("/nowhere/rac3.iso");
        // The image is not on disk, so it is not valid: nothing is gained from it either.
        let list = [found("rac3/ntsc", "SCUS_973.53", missing), found("rac2/ntsc", "SCUS_972.68", missing)];
        adopt(&mut config, &list);
        assert!(status(&config).iter().all(|d| d.path.is_none()));
        assert_eq!(config.disc_images.get("rac2/ntsc"), None, "Going Commando's is not this module's");
    }
}
