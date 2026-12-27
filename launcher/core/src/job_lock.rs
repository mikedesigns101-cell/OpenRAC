//! One job at a time in a game's data folder, also across the launcher's own runs: a job that
//! outlived the launcher that started it (on Linux and macOS a launcher that crashes leaves its
//! jobs running) must not have a second one writing beside it.
//!
//! The lock is a file the job's program holds open, as its standard input: the system lets go of it
//! when that program ends, however it ends, so it never has to be cleaned up and is never stale. The
//! launcher only takes it and hands it over; the tools need to know nothing about it.

use std::fs::{File, OpenOptions};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

/// How long a job waits for the one before it to let go: a program just stopped takes a moment to
/// be gone.
const PATIENCE: Duration = Duration::from_secs(5);

/// What the player reads when another job still holds the folder.
pub const BUSY: &str = "The game's files are still being made ready by a step that was left running. \
    Wait a minute and try again; if it still says this, restart your computer.";

/// The lock of the game whose data folder is `data`: beside it, as the data folder may not be there yet.
pub fn beside(data: &Path) -> PathBuf {
    data.with_file_name("preparing.lock")
}

/// Takes the lock at `path`: the file to give the job as its standard input. None when the file
/// cannot be made at all (a folder nothing can be written in, which the job then says itself).
pub fn take(path: &Path) -> Result<Option<File>, String> {
    take_within(path, PATIENCE)
}

fn take_within(path: &Path, patience: Duration) -> Result<Option<File>, String> {
    if let Some(dir) = path.parent() {
        let _ = std::fs::create_dir_all(dir);
    }
    let start = Instant::now();
    loop {
        match open(path) {
            Held::Ours(file) => return Ok(Some(file)),
            Held::NoFile => return Ok(None),
            Held::Another if start.elapsed() < patience => std::thread::sleep(Duration::from_millis(100)),
            Held::Another => return Err(BUSY.into()),
        }
    }
}

enum Held {
    Ours(File),
    Another,
    NoFile,
}

/// Windows: the file open for nobody else (no share mode). Every copy of the handle, the job's
/// too, is the same opening, so it lasts until the last one is closed.
#[cfg(windows)]
fn open(path: &Path) -> Held {
    use std::os::windows::fs::OpenOptionsExt;
    const SHARING_VIOLATION: i32 = 32;
    match OpenOptions::new().read(true).write(true).create(true).truncate(false).share_mode(0).open(path) {
        Ok(file) => Held::Ours(file),
        Err(e) if e.raw_os_error() == Some(SHARING_VIOLATION) => Held::Another,
        Err(_) => Held::NoFile,
    }
}

/// Elsewhere: flock, which belongs to the opening of the file and so goes with the job's copy of it.
#[cfg(not(windows))]
fn open(path: &Path) -> Held {
    match OpenOptions::new().read(true).write(true).create(true).truncate(false).open(path) {
        Ok(file) => match file.try_lock() {
            Ok(()) => Held::Ours(file),
            Err(std::fs::TryLockError::WouldBlock) => Held::Another,
            Err(std::fs::TryLockError::Error(_)) => Held::NoFile,
        },
        Err(_) => Held::NoFile,
    }
}

/// The folders a step that was cut short left beside `output`, as the extractor names them
/// (extractor/extract.py publish: `.<name>-` or `.<name>-old-` and eight characters). A stopped
/// step cannot remove its own, several GB each time. Only for the holder of the lock: nothing is
/// writing in them then.
pub fn leftovers(output: &Path) -> Vec<PathBuf> {
    let (Some(parent), Some(name)) = (output.parent(), output.file_name()) else { return Vec::new() };
    let prefix = format!(".{}-", name.to_string_lossy());
    let ours = |entry: &std::fs::DirEntry| {
        let file = entry.file_name();
        let Some(rest) = file.to_str().and_then(|n| n.strip_prefix(&prefix)) else { return false };
        let random = rest.strip_prefix("old-").unwrap_or(rest);
        random.len() == 8
            && random.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_')
            && entry.file_type().is_ok_and(|t| t.is_dir())
    };
    let Ok(entries) = std::fs::read_dir(parent) else { return Vec::new() };
    entries.flatten().filter(ours).map(|e| e.path()).collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_second_job_waits_for_the_first_ones_end() {
        let dir = tempfile::tempdir().unwrap();
        let lock = beside(&dir.path().join("active/rac2/data"));
        assert_eq!(lock, dir.path().join("active/rac2/preparing.lock"));
        let held = take(&lock).unwrap().expect("the folder can be written in");
        assert_eq!(take_within(&lock, Duration::from_millis(200)).unwrap_err(), BUSY);
        // Let go within the wait: the second one gets it.
        let gone = std::thread::spawn(move || {
            std::thread::sleep(Duration::from_millis(300));
            drop(held);
        });
        assert!(take(&lock).unwrap().is_some());
        gone.join().unwrap();
    }

    #[test]
    fn leftovers_are_only_the_extractors_own() {
        let dir = tempfile::tempdir().unwrap();
        let output = dir.path().join("ntsc");
        for name in ["ntsc", ".ntsc-a1b2_c3d", ".ntsc-old-abcdefgh", ".ntsc-mine", ".ntsc-NOTMINE1", "rac3"] {
            std::fs::create_dir_all(dir.path().join(name)).unwrap();
        }
        std::fs::write(dir.path().join(".ntsc-zzzzzzzz"), "a file").unwrap();
        let mut found = leftovers(&output);
        found.sort();
        assert_eq!(found, [dir.path().join(".ntsc-a1b2_c3d"), dir.path().join(".ntsc-old-abcdefgh")]);
        assert!(leftovers(&dir.path().join("nowhere/ntsc")).is_empty());
    }
}
