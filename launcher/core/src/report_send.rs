//! **Send report**: a game's crash report (or log) to the project's private mailbox
//! (launcher/tools/commando/buzon). [`package`] is what goes, and the same list is what the page
//! shows under "What is sent" ([`preview`]); [`send_once`] posts it. Nothing here runs unless the
//! player presses the button, and nothing names the player or the computer ([`scrub`]).
//! What the player writes in Bugs & suggestions goes the same way, as a file of [`WRITTEN`].

use std::io::{Cursor, Read, Seek, SeekFrom, Write};
use std::path::{Path, PathBuf};
use std::process::Stdio;
use std::sync::Mutex;

use crate::reports::{self, ReportEntry, ReportKind};

/// The mailbox's address, `https://<project>/api/report`. Empty until it exists: the Send report
/// button is not shown then.
pub const MAILBOX_URL: &str = "https://openrac-commando-buzon.vercel.app/api/report";

/// Points a test build (debug, or the `test-mailbox` feature) at another mailbox.
pub const URL_VAR: &str = "OPENRAC_MAILBOX_URL";

/// The largest .zip the mailbox takes.
pub const MAX_ZIP: usize = 1_000_000;

/// The player's line about what they were doing.
pub const MAX_NOTE: usize = 500;

/// In place of a report's file: the player's own words, with the latest game's logs for a bug
/// and none for a suggestion. Each goes as new, and needs no game played before.
pub const WRITTEN: [&str; 2] = ["bug", "suggestion"];

/// The most the player writes there.
pub const MAX_WRITTEN: usize = 2000;

/// Where reports go, or None: no mailbox yet, or a system without `curl`.
pub fn mailbox_url() -> Option<String> {
    if cfg!(target_os = "android") {
        return None;
    }
    let test_build = cfg!(any(debug_assertions, feature = "test-mailbox"));
    let url = test_build.then(|| std::env::var(URL_VAR).ok()).flatten().unwrap_or_else(|| MAILBOX_URL.to_string());
    (!url.is_empty()).then_some(url)
}

// ---- Privacy --------------------------------------------------------------------------

/// Who this is, so that it can be left out.
#[derive(Debug, Default, Clone)]
pub struct Who {
    /// The home folder.
    pub home: Option<String>,
    /// The account's name, the computer's, the online name: any of them.
    pub names: Vec<String>,
}

impl Who {
    /// This computer's, with `more` names (the launcher's online name and key).
    pub fn this_pc(more: &[String]) -> Who {
        let home = reports::home();
        let mut names: Vec<String> =
            ["USERNAME", "USER", "COMPUTERNAME", "HOSTNAME"].iter().filter_map(|v| std::env::var(v).ok()).collect();
        names.extend(home.as_deref().and_then(|h| h.rsplit(['/', '\\']).next()).map(str::to_string));
        names.extend_from_slice(more);
        Who { home, names }
    }
}

fn is_sep(c: char) -> bool {
    c == '/' || c == '\\'
}

fn same(a: char, b: char) -> bool {
    a == b || a.to_lowercase().eq(b.to_lowercase())
}

/// `word` at `at`, any case: where it ends.
fn word_at(text: &[char], at: usize, word: &[char]) -> Option<usize> {
    let end = at + word.len();
    (end <= text.len() && text[at..end].iter().zip(word).all(|(a, b)| same(*a, *b))).then_some(end)
}

/// The home folder at `at`, however it is written: either slash, doubled, any case.
fn home_at(text: &[char], at: usize, parts: &[Vec<char>]) -> Option<usize> {
    if at > 0 && text[at - 1].is_alphanumeric() {
        return None;
    }
    let mut end = at;
    for (i, part) in parts.iter().enumerate() {
        if i > 0 {
            let seps = text[end..].iter().take_while(|c| is_sep(**c)).count();
            if seps == 0 {
                return None;
            }
            end += seps;
        }
        end = word_at(text, end, part)?;
    }
    let ends = text.get(end).is_none_or(|c| is_sep(*c) || c.is_whitespace() || "\"':,;)<>|".contains(*c));
    ends.then_some(end)
}

/// Whether a whole path starts at `at`: a drive, a network share or a Unix root folder.
fn path_at(text: &[char], at: usize) -> bool {
    let get = |i: usize| text.get(at + i).copied().unwrap_or(' ');
    let before = at.checked_sub(1).map_or(' ', |i| text[i]);
    let opens = before.is_whitespace() || "\"'=([{,;".contains(before);
    match get(0) {
        c if c.is_ascii_alphabetic() => get(1) == ':' && is_sep(get(2)) && !before.is_alphanumeric(),
        '\\' => opens && get(1) == '\\' && get(2).is_alphanumeric(),
        '/' => {
            let first: String = text[at + 1..].iter().take_while(|c| c.is_alphanumeric()).collect();
            opens
                && ["home", "Users", "media", "mnt", "run", "var", "opt", "tmp", "Volumes", "private"]
                    .contains(&first.as_str())
                && is_sep(get(first.len() + 1))
        }
        _ => false,
    }
}

/// Every whole path keeps only its last part: `D:\a\b\game.iso` -> `…\game.iso`.
fn cut_folders(text: &[char]) -> Vec<char> {
    let mut out = Vec::with_capacity(text.len());
    let mut at = 0;
    while at < text.len() {
        if !path_at(text, at) {
            out.push(text[at]);
            at += 1;
            continue;
        }
        // Folder names may have spaces, so a path runs to a character no name can have (a colon
        // too, past the drive's) or to the next path.
        let mut end = at + 3;
        while end < text.len() && !"\"<>|*?:\r\n\t".contains(text[end]) && !path_at(text, end) {
            end += 1;
        }
        let end = end.min(text.len());
        let last = (at..end).rev().find(|&i| is_sep(text[i])).unwrap_or(at);
        out.push('…');
        out.extend_from_slice(&text[last..end]);
        at = end;
    }
    out
}

/// The account's short (8.3) name at `at`: `JUANPE~1` for "Juan Perez".
fn short_name_at(text: &[char], at: usize, stem: &[char]) -> Option<usize> {
    let tilde = word_at(text, at, stem)?;
    if text.get(tilde) != Some(&'~') {
        return None;
    }
    let digits = text[tilde + 1..].iter().take_while(|c| c.is_ascii_digit()).count();
    (digits > 0).then_some(tilde + 1 + digits)
}

/// `text` without anything that says whose computer it is: the home folder as `~`, every other
/// whole path down to its file's name, the account's, computer's and online names as `<user>`, and
/// no e-mail or network addresses.
pub fn scrub(text: &str, who: &Who) -> String {
    // Addresses first: once a name in one is `<user>`, its domain no longer reads as an e-mail's.
    let chars: Vec<char> = hide_addresses(text).chars().collect();

    let home: Vec<Vec<char>> = who
        .home
        .as_deref()
        .map(|h| h.split(['/', '\\']).filter(|p| !p.is_empty()).map(|p| p.chars().collect()).collect())
        .unwrap_or_default();
    // A one-folder home ("/root") keeps its leading slash outside the match.
    let mut tidied = Vec::with_capacity(chars.len());
    let mut at = 0;
    while at < chars.len() {
        match (!home.is_empty()).then(|| home_at(&chars, at, &home)).flatten() {
            Some(end) => {
                if tidied.last().is_some_and(|c| is_sep(*c)) && who.home.as_deref().is_some_and(|h| h.starts_with('/'))
                {
                    tidied.pop();
                }
                tidied.push('~');
                at = end;
            }
            None => {
                tidied.push(chars[at]);
                at += 1;
            }
        }
    }

    let chars = cut_folders(&tidied);
    let mut names: Vec<Vec<char>> = who.names.iter().map(|n| n.trim().chars().collect()).collect();
    names.retain(|n: &Vec<char>| n.len() >= 2);
    // The longest first: "Juan Perez" before "Juan".
    names.sort_by_key(|n| std::cmp::Reverse(n.len()));
    let stems: Vec<Vec<char>> =
        names.iter().map(|n| n.iter().filter(|c| !matches!(c, ' ' | '.')).take(6).copied().collect()).collect();
    let bounded = |i: usize| chars.get(i).is_none_or(|c| !c.is_alphanumeric());

    let mut out = String::with_capacity(chars.len());
    let mut at = 0;
    while at < chars.len() {
        let found = (at == 0 || bounded(at - 1))
            .then(|| {
                stems
                    .iter()
                    .find_map(|s| short_name_at(&chars, at, s))
                    .or_else(|| names.iter().find_map(|n| word_at(&chars, at, n).filter(|&e| bounded(e))))
            })
            .flatten();
        match found {
            Some(end) => {
                out.push_str("<user>");
                at = end;
            }
            None => {
                out.push(chars[at]);
                at += 1;
            }
        }
    }
    out
}

/// E-mail addresses as `<email>`, IPv4 addresses (but this computer's own 127.x) as `<address>`.
fn hide_addresses(text: &str) -> String {
    let part = |c: char| c.is_alphanumeric() || "._%+-@".contains(c);
    let mut out = String::with_capacity(text.len());
    let mut rest = text;
    while !rest.is_empty() {
        let skip = rest.find(part).unwrap_or(rest.len());
        out.push_str(&rest[..skip]);
        rest = &rest[skip..];
        let end = rest.find(|c| !part(c)).unwrap_or(rest.len());
        let (word, after) = rest.split_at(end);
        let trimmed = word.trim_end_matches('.');
        let octets: Vec<&str> = trimmed.split('.').collect();
        let ip =
            octets.len() == 4 && octets.iter().all(|o| o.len() <= 3 && o.parse::<u8>().is_ok()) && octets[0] != "127";
        let email = trimmed
            .split_once('@')
            .is_some_and(|(name, host)| !name.is_empty() && host.contains('.') && !host.contains('@'));
        if ip || email {
            out.push_str(if ip { "<address>" } else { "<email>" });
            out.push_str(&word[trimmed.len()..]);
        } else {
            out.push_str(word);
        }
        rest = after;
    }
    out
}

// ---- What goes ------------------------------------------------------------------------

/// The version of the installed mod, from its manifest.
fn mod_version(data: &Path) -> String {
    std::fs::read_to_string(data.join("plugins/commando-protocol/openrac-mod.json"))
        .ok()
        .and_then(|t| serde_json::from_str::<serde_json::Value>(&t).ok())
        .and_then(|m| m.get("version")?.as_str().map(str::to_string))
        .unwrap_or_else(|| "unknown".into())
}

/// A file's first `head` and last `tail` bytes, the middle said to be left out; whole when it is
/// no longer than both.
fn ends(path: &Path, head: u64, tail: u64) -> Option<String> {
    let mut file = std::fs::File::open(path).ok()?;
    let len = file.metadata().ok()?.len();
    let mut read = |from: u64, n: u64| {
        let mut bytes = Vec::new();
        file.seek(SeekFrom::Start(from)).ok()?;
        (&mut file).take(n).read_to_end(&mut bytes).ok()?;
        Some(String::from_utf8_lossy(&bytes).into_owned())
    };
    if len <= head + tail {
        return read(0, len);
    }
    let start = read(0, head)?;
    let end = read(len - tail, tail)?;
    // Whole lines only: a cut one could split a path or a name past recognising.
    let start = &start[..start.rfind('\n').map_or(0, |i| i + 1)];
    let end = end.split_once('\n').map_or("", |(_, rest)| rest);
    Some(format!("{start}[... {} bytes left out ...]\n{end}", len - head - tail))
}

fn cap(text: &str, chars: usize) -> String {
    text.chars().take(chars).collect()
}

fn entry_of(data: &Path, file: &str) -> Result<ReportEntry, String> {
    reports::resolve(data, file)?;
    reports::list(data).into_iter().find(|e| e.file == file).ok_or_else(|| format!("{file} is not there any more"))
}

/// The crash report and the session log that `entry` stands for, whichever of the two it is.
fn pair(data: &Path, entry: &ReportEntry) -> (Option<PathBuf>, Option<PathBuf>) {
    let main = reports::resolve(data, &entry.file).ok();
    let other = entry.session.as_deref().and_then(|session| {
        reports::list(data)
            .into_iter()
            .find(|e| e.kind != entry.kind && e.session.as_deref() == Some(session))
            .and_then(|e| reports::resolve(data, &e.file).ok())
    });
    match entry.kind {
        ReportKind::Crash => {
            // A report from before sessions had ids: the latest log of its program.
            let log = other.or_else(|| {
                let log = data.join(format!("{}.log", entry.program.as_deref()?));
                log.is_file().then_some(log)
            });
            (main, log)
        }
        ReportKind::Session => (other, main),
    }
}

/// What makes a report the same report: its crash, else its session.
pub fn key(data: &Path, game: &str, file: &str) -> Result<String, String> {
    let entry = entry_of(data, file)?;
    let (crash, _) = pair(data, &entry);
    let what = crash
        .and_then(|p| p.file_name().map(|n| n.to_string_lossy().into_owned()))
        .or_else(|| entry.session.clone())
        .unwrap_or_else(|| format!("{file}:{}", entry.size));
    Ok(format!("{game}/{what}"))
}

/// What the request is: the report, the versions, who to leave out.
pub struct Ask<'a> {
    pub data: &'a Path,
    pub game: &'a str,
    pub file: &'a str,
    pub note: &'a str,
    pub launcher_version: &'a str,
    pub launcher_log: Option<&'a Path>,
    pub who: &'a Who,
}

/// How much of the logs goes: the session's start and end, the launcher's end.
struct Limits {
    head: u64,
    tail: u64,
    launcher: u64,
}

/// The files of a [`WRITTEN`] one. The mailbox takes the kinds and names of a crash report alone
/// (buzon.js `check`), so it goes as a session whose reason says what it is.
fn written(ask: &Ask, limits: &Limits) -> Vec<(&'static str, String)> {
    let clean = |text: &str| scrub(text, ask.who);
    // A name in the player's own words is one they chose to give, to be answered.
    let own = Who { home: ask.who.home.clone(), names: Vec::new() };
    let last = (ask.file == "bug").then(|| reports::list(ask.data).into_iter().next()).flatten();
    let (crash, log) = last.as_ref().map_or((None, None), |e| pair(ask.data, e));
    let version = clean(&mod_version(ask.data));
    let head = serde_json::json!({
        "format": "openrac-commando-report",
        "v": 1,
        "kind": "session",
        "launcher": cap(ask.launcher_version, 40),
        "mod": cap(&version, 40),
        "game": cap(ask.game, 16),
        "planet": last.as_ref().and_then(|e| e.planet.as_deref()).map(|p| cap(p, 60)),
        "level": last.as_ref().and_then(|e| e.level),
        "reason": format!("{}, written by the player", ask.file),
        "when": crate::discord::now_sec(),
    });
    let summary = format!("A {} the player wrote. Launcher {}, mod {version}.\n", ask.file, ask.launcher_version);
    let mut out = vec![
        ("report.json", format!("{head:#}\n")),
        ("note.txt", format!("{}\n", scrub(&cap(ask.note.trim(), MAX_WRITTEN), &own))),
        ("summary.txt", summary),
    ];
    if let Some(text) = crash.and_then(|p| ends(&p, limits.head * 4, limits.head * 2)) {
        out.push(("crash.txt", clean(&text)));
    }
    let text = log.and_then(|p| ends(&p, limits.head, limits.tail));
    out.push(("session.log", text.map_or_else(|| "(no game log goes with it)\n".into(), |t| clean(&t))));
    if ask.file == "bug" {
        if let Some(text) = ask.launcher_log.and_then(|p| ends(p, 0, limits.launcher)) {
            out.push(("launcher.log", clean(&text)));
        }
    }
    out
}

fn files(ask: &Ask, limits: &Limits) -> Result<Vec<(&'static str, String)>, String> {
    if WRITTEN.contains(&ask.file) {
        return Ok(written(ask, limits));
    }
    let entry = entry_of(ask.data, ask.file)?;
    let (crash, log) = pair(ask.data, &entry);
    let clean = |text: &str| scrub(text, ask.who);
    let note = cap(ask.note.split_whitespace().collect::<Vec<_>>().join(" ").as_str(), MAX_NOTE);

    // The crash's words even when the row pressed is its session's log.
    let crash_entry = crash.as_ref().and_then(|p| p.file_name()).and_then(|n| {
        reports::list(ask.data).into_iter().find(|e| e.file == format!("crashes/{}", n.to_string_lossy()))
    });
    let what = crash_entry.as_ref().unwrap_or(&entry);
    let head = serde_json::json!({
        "format": "openrac-commando-report",
        "v": 1,
        "kind": if crash.is_some() { "crash" } else { "session" },
        "launcher": cap(ask.launcher_version, 40),
        "mod": cap(&clean(&mod_version(ask.data)), 40),
        "game": cap(ask.game, 16),
        "planet": what.planet.as_deref().map(|p| cap(p, 60)),
        "level": what.level,
        "reason": what.reason.as_deref().map(|r| cap(&clean(r), 600)),
        "when": what.time,
    });
    let mut out = vec![("report.json", format!("{head:#}\n"))];
    if !note.is_empty() {
        out.push(("note.txt", format!("{}\n", clean(&note))));
    }
    let summary = reports::copy_text(ask.data, &what.file, ask.launcher_version)?;
    // Its last line is about saving a .zip to attach: not for one that is being sent.
    let summary = summary.split("\n(The full report and log:").next().unwrap_or_default();
    out.push(("summary.txt", clean(summary)));
    if let Some(text) = crash.and_then(|p| ends(&p, limits.head * 4, limits.head * 2)) {
        out.push(("crash.txt", clean(&text)));
    }
    if let Some(text) = log.and_then(|p| ends(&p, limits.head, limits.tail)) {
        out.push(("session.log", clean(&text)));
    }
    if let Some(text) = ask.launcher_log.and_then(|p| ends(p, 0, limits.launcher)) {
        out.push(("launcher.log", clean(&text)));
    }
    Ok(out)
}

fn zip_of(files: &[(&str, String)]) -> Result<Vec<u8>, String> {
    let broke = |e: &dyn std::fmt::Display| format!("the report could not be packed ({e})");
    let mut zip = zip::ZipWriter::new(Cursor::new(Vec::new()));
    let options = zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
    for (name, text) in files {
        zip.start_file(*name, options).map_err(|e| broke(&e))?;
        zip.write_all(text.as_bytes()).map_err(|e| broke(&e))?;
    }
    Ok(zip.finish().map_err(|e| broke(&e))?.into_inner())
}

/// The report's files and their .zip, at most [`MAX_ZIP`]: while it is bigger, less of the middle
/// of the logs goes.
pub fn package(ask: &Ask) -> Result<(Vec<(&'static str, String)>, Vec<u8>), String> {
    let mut limits = Limits { head: 32 * 1024, tail: 384 * 1024, launcher: 64 * 1024 };
    loop {
        let files = files(ask, &limits)?;
        let zip = zip_of(&files)?;
        if zip.len() <= MAX_ZIP {
            return Ok((files, zip));
        }
        if limits.tail < 1024 {
            return Err("this report is too big to send: save it as a file instead".into());
        }
        limits = Limits { head: limits.head / 2, tail: limits.tail / 2, launcher: limits.launcher / 2 };
    }
}

/// The exact text that goes, file by file.
pub fn preview(ask: &Ask) -> Result<String, String> {
    let (files, _) = package(ask)?;
    Ok(files
        .iter()
        .map(|(name, text)| format!("===== {name} =====\n{}\n", text.trim_end()))
        .collect::<Vec<_>>()
        .join("\n"))
}

// ---- Sending --------------------------------------------------------------------------

/// The reports already sent, beside launcher.json: `{key: code}`.
fn sent(store: &Path) -> serde_json::Map<String, serde_json::Value> {
    std::fs::read_to_string(store).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default()
}

/// The code a report was sent as, if it was.
pub fn sent_code(store: &Path, key: &str) -> Option<String> {
    sent(store).get(key)?.as_str().map(str::to_string)
}

fn remember(store: &Path, key: &str, code: &str) {
    let mut all = sent(store);
    all.insert(key.to_string(), code.into());
    // The newest few hundred are plenty (the map keeps the order they went in).
    while all.len() > 300 {
        let Some(first) = all.keys().next().cloned() else { break };
        all.shift_remove(&first);
    }
    let _ = std::fs::write(store, format!("{:#}\n", serde_json::Value::Object(all)));
}

/// The answer's code: letters, digits and dashes (it is shown to the player).
fn code_in(body: &str) -> Option<String> {
    let code = serde_json::from_str::<serde_json::Value>(body).ok()?.get("code")?.as_str()?.to_string();
    (!code.is_empty() && code.len() <= 16 && code.chars().all(|c| c.is_ascii_alphanumeric() || c == '-'))
        .then_some(code)
}

const NO_CONNECTION: &str = "Could not reach us. Check your internet connection and try again.";
const BUSY: &str = "Our mailbox is busy right now. Please try again later.";

/// Posts the .zip to `url` with the system's `curl` (as the mods are fetched, remote.rs): the code.
fn post(url: &str, zip: &[u8]) -> Result<String, String> {
    let local = url.starts_with("http://127.0.0.1:");
    if !local && !url.starts_with("https://") {
        return Err("the mailbox's address is not an https one".into());
    }
    let mut cmd = crate::detect::quiet(Path::new("curl"));
    cmd.args(["-q", "-s", "--connect-timeout", "10", "--max-time", "60", "-X", "POST"]);
    cmd.args(["-H", "Content-Type: application/zip", "-H", "Expect:", "--data-binary", "@-", "-w", "\n%{http_code}"]);
    cmd.args(["--proto", if local { "=http" } else { "=https" }]);
    if local {
        cmd.args(["--noproxy", "127.0.0.1"]);
    }
    cmd.arg(url).stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::null());
    let mut child = cmd.spawn().map_err(|e| format!("curl cannot be started ({e}): save the report as a file"))?;
    if let Some(mut stdin) = child.stdin.take() {
        // A server that hangs up early closes this pipe; its answer says why.
        let _ = stdin.write_all(zip);
    }
    let out = child.wait_with_output().map_err(|_| NO_CONNECTION.to_string())?;
    let text = String::from_utf8_lossy(&out.stdout);
    let (body, status) = text.rsplit_once('\n').unwrap_or(("", "000"));
    match status.trim() {
        "200" => code_in(body).ok_or_else(|| "Our mailbox gave an answer we do not understand.".into()),
        "000" => Err(NO_CONNECTION.into()),
        // Its own daily limit, or the firewall's (ten minutes, and a page that is not JSON).
        "429" => Err(BUSY.into()),
        "413" => Err("This report is too big for our mailbox. Save it as a file instead.".into()),
        other => Err(format!("Our mailbox could not take the report (error {}).", cap(other, 3))),
    }
}

/// Posts a report unless it went before: one at a time, so that two buttons cannot send it twice.
pub fn send_once(store: &Path, url: &str, ask: &Ask) -> Result<String, String> {
    static ONE: Mutex<()> = Mutex::new(());
    let _one = ONE.lock().unwrap_or_else(|e| e.into_inner());
    if WRITTEN.contains(&ask.file) {
        // No file of it to save instead, which some of the errors offer.
        let short = |e: String| match e.find(": save ").or_else(|| e.find(" Save it")) {
            Some(at) => e[..at].to_string(),
            None => e,
        };
        return package(ask).and_then(|(_, zip)| post(url, &zip)).map_err(short);
    }
    let key = key(ask.data, ask.game, ask.file)?;
    if let Some(code) = sent_code(store, &key) {
        return Ok(code);
    }
    let (_, zip) = package(ask)?;
    let code = post(url, &zip)?;
    remember(store, &key, &code);
    Ok(code)
}

#[cfg(test)]
mod tests {
    use std::net::TcpListener;
    use std::sync::atomic::{AtomicUsize, Ordering};
    use std::sync::Arc;

    use super::*;

    fn who() -> Who {
        Who {
            home: Some("C:\\Users\\Juan Perez".into()),
            names: vec!["Juan Perez".into(), "DESKTOP-AB12".into(), "ZapRider_77".into()],
        }
    }

    #[test]
    fn scrubs_the_home_folder_however_it_is_written() {
        for (from, to) in [
            (r"C:\Users\Juan Perez\OpenRAC\x.iso", r"~\OpenRAC\x.iso"),
            ("C:/Users/Juan Perez/OpenRAC/x.iso", "~/OpenRAC/x.iso"),
            (r"C:\\Users\\Juan Perez\\x", r"~\\x"),
            (r"c:\users\juan perez/AppData\x", r"~/AppData\x"),
            (r"--data C:\Users\Juan Perez", "--data ~"),
            (r"C:\Users\JUANPE~1\AppData\Local\Temp\a.tmp", r"…\a.tmp"),
            (r"\\?\C:\Users\Juan Perez\a", r"\\?\~\a"),
            ("file:///C:/Users/Juan Perez/a.png", "file:///~/a.png"),
            ("by juan perez on desktop-ab12, ZapRider_77", "by <user> on <user>, <user>"),
            (r"user JUANPE~1 here", "user <user> here"),
        ] {
            assert_eq!(scrub(from, &who()), to, "{from}");
        }
    }

    #[test]
    fn keeps_only_the_file_name_of_any_other_path() {
        for (from, to) in [
            (r#"disc "E:\My Games\PS2 (mine)\rac2.iso" read"#, r#"disc "…\rac2.iso" read"#),
            ("from D:/roms/ps2/rac3.iso", "from …/rac3.iso"),
            (r"D:\a\b.txt: not found", r"…\b.txt: not found"),
            (r"copy C:\one two\a.txt D:\three\b.txt", r"copy …\a.txt …\b.txt"),
            (r"\\SERVER\share\deep\c.bin", r"…\c.bin"),
            ("at /home/juan/.local/x/log.txt", "at …/log.txt"),
            (r"E:\secret", r"…\secret"),
        ] {
            assert_eq!(scrub(from, &who()), to, "{from}");
        }
        // Not paths, or not whole ones.
        for same in ["https://openrac.dev/a/b", "data/port/ntsc", r"~\OpenRAC\saves", "ratio 3/4, level: 2"] {
            assert_eq!(scrub(same, &who()), same);
        }
    }

    #[test]
    fn hides_network_and_mail_addresses_but_not_versions() {
        let out = scrub("to 192.168.1.20:28785 and a.b@c.org; 127.0.0.1, 32.0.15.6094, 10.0.19045.", &who());
        assert_eq!(out, "to <address>:28785 and <email>; 127.0.0.1, 32.0.15.6094, 10.0.19045.");
        // An address that carries the player's name goes whole, its domain too.
        assert_eq!(scrub("ZapRider_77@zap-studio.com wrote", &who()), "<email> wrote");
    }

    /// A data folder as the game leaves it (the shape of a real session's header and report),
    /// with the player's name written every way a path can carry it.
    fn data_with_leaks() -> tempfile::TempDir {
        let dir = tempfile::tempdir().unwrap();
        let data = dir.path();
        std::fs::create_dir_all(data.join("crashes")).unwrap();
        std::fs::create_dir_all(data.join("plugins/commando-protocol")).unwrap();
        std::fs::write(data.join("plugins/commando-protocol/openrac-mod.json"), r#"{"version":"0.3.1"}"#).unwrap();
        std::fs::write(
            data.join("crashes/crash-2026-12-13_21-45-20.txt"),
            "==== OpenRAC crash report ====\nReason:   read at game address 0x25EC4B84, which is not mapped\nKind:     exception\nWhen:     2026-12-13 21:45:20 +0100 (the session began 2026-12-13 19:14:27 +0100)\nProgram:  openrac-rac2-ntsc, OpenRAC 1.2.0, commit 15140d37\nGame:     level 1, game mode 0, frame 528351\n\nBacktrace (the newest call first):\n0  commando_protocol.dll+0x187744\n1  openrac-rac2-ntsc.exe+0x36F014 openrac::mods::tick_boundary + 68 (C:\\Users\\Juan Perez\\src\\mods.cpp:3172)\n",
        )
        .unwrap();
        let log = [
            "==== OpenRAC session ====",
            "session   2026-12-13 19:14:27 +0100",
            "openrac   0.3.0, commit 0777e00b",
            "game      rac2-ntsc: Ratchet & Clank: Going Commando (NTSC-U), disc SCUS_972.68",
            r#"command   openrac-rac2-ntsc --data "C:\Users\Juan Perez\OpenRAC Commando\active\rac2\data" --cards "D:\Juan Perez backups\saves""#,
            "=========================",
            "[info] cache C:/Users/Juan Perez/.cache/openrac and c:\\\\users\\\\juan perez\\\\x",
            "[info] temp C:\\Users\\JUANPE~1\\AppData\\Local\\Temp\\x.tmp on DESKTOP-AB12",
            "[info] now playing level 1",
            "[info] hello ZapRider_77 from 203.0.113.9",
            "[error] ==== the program stopped: fault ====",
        ]
        .join("\n");
        std::fs::write(data.join("openrac-rac2-ntsc.log"), log).unwrap();
        std::fs::write(data.join("launcher.log"), "[x] started; disc E:\\Juan Perez\\rac2.iso\n").unwrap();
        dir
    }

    fn ask<'a>(data: &'a Path, launcher: &'a Path, who: &'a Who, note: &'a str) -> Ask<'a> {
        Ask {
            data,
            game: "rac2",
            file: "crashes/crash-2026-12-13_21-45-20.txt",
            note,
            launcher_version: "0.3.1",
            launcher_log: Some(launcher),
            who,
        }
    }

    fn unpacked(zip: &[u8]) -> Vec<(String, String)> {
        let mut archive = zip::ZipArchive::new(Cursor::new(zip)).unwrap();
        (0..archive.len())
            .map(|i| {
                let mut file = archive.by_index(i).unwrap();
                let mut text = String::new();
                file.read_to_string(&mut text).unwrap();
                (file.name().unwrap().to_string(), text)
            })
            .collect()
    }

    #[test]
    fn the_package_is_the_preview_and_names_nobody() {
        let dir = data_with_leaks();
        let launcher = dir.path().join("launcher.log");
        let who = who();
        let ask = ask(dir.path(), &launcher, &who, "  Juan Perez was\nfighting a boss ");
        let (files, zip) = package(&ask).unwrap();
        let names: Vec<&str> = files.iter().map(|f| f.0).collect();
        assert_eq!(names, ["report.json", "note.txt", "summary.txt", "crash.txt", "session.log", "launcher.log"]);
        assert!(zip.len() <= MAX_ZIP);
        let inside = unpacked(&zip);
        assert_eq!(inside, files.iter().map(|(n, t)| (n.to_string(), t.clone())).collect::<Vec<_>>());
        for (name, text) in &inside {
            let low = text.to_lowercase();
            for leak in [
                "juan",
                "perez",
                "juanpe",
                "desktop-ab12",
                "zaprider",
                "203.0.113.9",
                "users\\",
                "users/",
                "c:\\",
                "c:/",
                "d:\\",
                "e:\\",
            ] {
                assert!(!low.contains(leak), "{leak} in {name}: {text}");
            }
        }
        let head: serde_json::Value = serde_json::from_str(&inside[0].1).unwrap();
        assert_eq!(head["mod"], "0.3.1");
        assert_eq!(head["launcher"], "0.3.1");
        assert_eq!(head["kind"], "crash");
        assert_eq!(head["level"], 1);
        assert_eq!(inside[1].1, "<user> was fighting a boss\n");
        assert!(!inside[2].1.contains("Save report"));
        let preview = preview(&ask).unwrap();
        assert!(files.iter().all(|(n, t)| preview.contains(&format!("===== {n} =====\n{}", t.trim_end()))));
        // The crash and its session's log are one report.
        assert_eq!(
            key(dir.path(), "rac2", ask.file).unwrap(),
            key(dir.path(), "rac2", "openrac-rac2-ntsc.log").unwrap()
        );
    }

    #[test]
    fn what_the_player_writes_goes_with_or_without_a_game() {
        let dir = data_with_leaks();
        let launcher = dir.path().join("launcher.log");
        let store = dir.path().join("sent-reports.json");
        let who = who();
        let mut ask = ask(dir.path(), &launcher, &who, " It never starts.\nJuan Perez ");
        let names = |ask: &Ask| package(ask).unwrap().0.into_iter().map(|f| f.0).collect::<Vec<_>>();
        ask.file = "bug";
        let files = package(&ask).unwrap().0;
        assert_eq!(names(&ask), ["report.json", "note.txt", "summary.txt", "crash.txt", "session.log", "launcher.log"]);
        // The name they signed with goes; the one in the logs does not.
        assert_eq!(files[1].1, "It never starts.\nJuan Perez\n");
        assert!(files.iter().all(|(name, text)| *name == "note.txt" || !text.to_lowercase().contains("perez")));
        ask.file = "suggestion";
        assert_eq!(names(&ask), ["report.json", "note.txt", "summary.txt", "session.log"]);
        // Nothing played yet, the setup failed: the launcher's log still goes.
        let empty = tempfile::tempdir().unwrap();
        ask.data = empty.path();
        ask.file = "bug";
        assert_eq!(names(&ask), ["report.json", "note.txt", "summary.txt", "session.log", "launcher.log"]);
        // Two are two, not one sent before.
        let (url, count) =
            server("HTTP/1.1 200 OK\r\nContent-Length: 20\r\nConnection: close\r\n\r\n{\"code\":\"ABCD-1234\"}");
        assert_eq!(send_once(&store, &url, &ask).unwrap(), "ABCD-1234");
        assert_eq!(send_once(&store, &url, &ask).unwrap(), "ABCD-1234");
        assert_eq!(count.load(Ordering::SeqCst), 2);
    }

    #[test]
    fn a_huge_log_that_hardly_packs_still_fits() {
        let dir = data_with_leaks();
        // Pseudo-random text: deflate takes little off it.
        let mut x = 1u64;
        let noise: String = (0..3_000_000)
            .map(|i| {
                x = x.wrapping_mul(6_364_136_223_846_793_005).wrapping_add(1);
                if i % 80 == 79 {
                    '\n'
                } else {
                    char::from(33 + ((x >> 33) % 94) as u8)
                }
            })
            .collect();
        std::fs::write(dir.path().join("openrac-rac2-ntsc.log"), format!("first line\n{noise}\nlast line")).unwrap();
        let launcher = dir.path().join("launcher.log");
        let who = who();
        let mut ask = ask(dir.path(), &launcher, &who, "");
        ask.file = "openrac-rac2-ntsc.log";
        let (files, zip) = package(&ask).unwrap();
        assert!(zip.len() <= MAX_ZIP, "{}", zip.len());
        let log = &files.iter().find(|f| f.0 == "session.log").unwrap().1;
        assert!(log.starts_with("first line\n") && log.ends_with("last line") && log.contains("bytes left out"));
    }

    /// A mailbox on 127.0.0.1 that answers `answer` to each request, and counts them.
    fn server(answer: &'static str) -> (String, Arc<AtomicUsize>) {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let url = format!("http://127.0.0.1:{}/api/report", listener.local_addr().unwrap().port());
        let count = Arc::new(AtomicUsize::new(0));
        let seen = count.clone();
        std::thread::spawn(move || {
            for mut stream in listener.incoming().flatten() {
                seen.fetch_add(1, Ordering::SeqCst);
                let mut request = Vec::new();
                let mut chunk = [0u8; 4096];
                loop {
                    let n = stream.read(&mut chunk).unwrap_or(0);
                    request.extend_from_slice(&chunk[..n]);
                    let text = String::from_utf8_lossy(&request).to_lowercase();
                    let length = text
                        .split_once("content-length:")
                        .and_then(|(_, rest)| rest.split_whitespace().next()?.parse::<usize>().ok());
                    let body = request.windows(4).position(|w| w == b"\r\n\r\n").map(|i| request.len() - i - 4);
                    if n == 0 || matches!((length, body), (Some(l), Some(b)) if b >= l) {
                        break;
                    }
                }
                let _ = stream.write_all(answer.as_bytes());
            }
        });
        (url, count)
    }

    #[test]
    fn sends_once_and_only_when_asked() {
        let dir = data_with_leaks();
        let launcher = dir.path().join("launcher.log");
        let store = dir.path().join("sent-reports.json");
        let who = who();
        let ask = ask(dir.path(), &launcher, &who, "");
        let (url, count) =
            server("HTTP/1.1 200 OK\r\nContent-Length: 20\r\nConnection: close\r\n\r\n{\"code\":\"ABCD-1234\"}");
        // Looking at it sends nothing.
        preview(&ask).unwrap();
        key(dir.path(), "rac2", ask.file).unwrap();
        assert_eq!(count.load(Ordering::SeqCst), 0);
        assert_eq!(send_once(&store, &url, &ask).unwrap(), "ABCD-1234");
        assert_eq!(send_once(&store, &url, &ask).unwrap(), "ABCD-1234");
        assert_eq!(count.load(Ordering::SeqCst), 1);
        assert_eq!(sent_code(&store, &key(dir.path(), "rac2", ask.file).unwrap()).as_deref(), Some("ABCD-1234"));
    }

    #[test]
    fn says_why_it_did_not_go_and_can_try_again() {
        let dir = data_with_leaks();
        let launcher = dir.path().join("launcher.log");
        let store = dir.path().join("sent-reports.json");
        let who = who();
        let ask = ask(dir.path(), &launcher, &who, "");
        // A port nobody listens on.
        let free = TcpListener::bind("127.0.0.1:0").unwrap().local_addr().unwrap().port();
        let error = send_once(&store, &format!("http://127.0.0.1:{free}/api/report"), &ask).unwrap_err();
        assert_eq!(error, NO_CONNECTION);
        // The mailbox's own 429 (JSON) and the firewall's (a page).
        let (full, _) =
            server("HTTP/1.1 429 Too Many\r\nContent-Length: 16\r\nConnection: close\r\n\r\n{\"error\":\"full\"}");
        assert_eq!(send_once(&store, &full, &ask).unwrap_err(), BUSY);
        let (wall, _) = server(
            "HTTP/1.1 429 Too Many\r\nContent-Length: 25\r\nConnection: close\r\n\r\n<html>\n<p>429</p>\n</html>",
        );
        assert_eq!(send_once(&store, &wall, &ask).unwrap_err(), BUSY);
        let (odd, _) = server("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}");
        assert!(send_once(&store, &odd, &ask).is_err());
        assert!(send_once(&store, "http://example.com/api/report", &ask).unwrap_err().contains("https"));
        assert!(!store.exists(), "nothing that failed counts as sent");
        // And it can go once the mailbox answers.
        let (open, _) =
            server("HTTP/1.1 200 OK\r\nContent-Length: 20\r\nConnection: close\r\n\r\n{\"code\":\"ABCD-1234\"}");
        assert_eq!(send_once(&store, &open, &ask).unwrap(), "ABCD-1234");
    }
}
