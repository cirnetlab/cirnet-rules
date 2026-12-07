//! Exact local Git snapshots of the staged Context store.

use crate::sha256;
use std::collections::BTreeMap;
use std::io::{BufRead, BufReader, Read, Write};
use std::path::Path;
use std::process::{Command, Stdio};

const CONTEXT_DIRECTORY: &str = "management/context";
// Import seal from Rules Phase 2 revision a0ba3a4d7ad0f8928ce0f7d34953fad27f1c1f98.
const MANIFEST_DIGEST: &str = "f90a61c9882930741c5948176ea977a6bf982e1f5d98fdb092911f58cc4ac334";
const LICENSE_DIGEST: &str = "3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986";
// SHA-256 of sorted `destination sha256\n` entries for archive/ in the pinned migration manifest.
const ARCHIVE_DIGEST: &str = "834a444a93e6abf071f024b3710bd85ab286d0f1c570950ad0989b57746d4ccb";

#[derive(Debug)]
pub struct CommittedStore {
    pub revision: String,
    pub files: BTreeMap<String, Vec<u8>>,
}

/// Read the staged Context store from a full, locally available SHA-1 commit ID.
///
/// Rejects an invalid root or revision, non-regular storage entries, unreadable
/// objects, or changed sealed history. Reads raw object bytes independent of
/// worktree contents and disallows Git network transports.
pub fn load(repo: &Path, revision: &str) -> Result<CommittedStore, String> {
    if !is_object_id(revision) {
        return Err("a full 40-digit Git commit ID is required".into());
    }
    let revision = revision.to_ascii_lowercase();
    let repo = worktree_root(repo)?;
    let selector = format!("{revision}^{{commit}}");
    let resolved = git_output(
        &repo,
        &["rev-parse", "--verify", "--end-of-options", &selector],
    )
    .map_err(|_| format!("commit {revision} is unavailable in the selected local repository"))?;
    if resolved.strip_suffix(b"\n") != Some(revision.as_bytes()) {
        return Err(format!("{revision} is not an exact Git commit ID"));
    }

    let tree = git_output(
        &repo,
        &[
            "ls-tree",
            "-r",
            "-z",
            "--full-tree",
            &revision,
            "--",
            CONTEXT_DIRECTORY,
        ],
    )?;
    let files = read_blobs(&repo, tree_blobs(&tree)?)?;
    verify_seals(&files)?;
    Ok(CommittedStore { revision, files })
}

/// Verify a declared binding against the local worktree root, HEAD and local
/// origin configuration. Git never resolves or contacts the declared remote.
pub fn verify_binding(repo: &Path, origin: &str, revision: &str) -> Result<String, String> {
    if !origin.starts_with("https://") || !is_object_id(revision) {
        return Err("binding requires a committed HTTPS origin and full Git revision".to_owned());
    }
    let repo = worktree_root(repo)?;
    let configured = git_output(
        &repo,
        &[
            "config",
            "--local",
            "--no-includes",
            "-z",
            "--get-all",
            "remote.origin.url",
        ],
    )?;
    if configured.strip_suffix(b"\0") != Some(origin.as_bytes()) {
        return Err("local Git origin does not match the declared repository".to_owned());
    }
    let head = git_output(&repo, &["rev-parse", "--verify", "HEAD^{commit}"])?;
    if head.strip_suffix(b"\n") != Some(revision.as_bytes()) {
        return Err("local Git HEAD does not match the declared revision".to_owned());
    }
    repo.into_os_string()
        .into_string()
        .map_err(|_| "verified repository path is not UTF-8".to_owned())
}

fn worktree_root(repo: &Path) -> Result<std::path::PathBuf, String> {
    let repo = repo
        .canonicalize()
        .map_err(|error| format!("cannot resolve repository root: {error}"))?;
    let root = git_output(&repo, &["rev-parse", "--show-toplevel"])?;
    let root = std::str::from_utf8(&root).map_err(|_| "Git repository path is not UTF-8")?;
    let root = root.trim_end_matches(['\r', '\n']);
    if Path::new(root).canonicalize().ok().as_ref() != Some(&repo) {
        return Err("the selected path must be a Git worktree root".into());
    }
    Ok(repo)
}

fn is_object_id(value: &str) -> bool {
    value.len() == 40 && value.bytes().all(|byte| byte.is_ascii_hexdigit())
}

fn git(repo: &Path) -> Command {
    let mut command = Command::new("git");
    command.current_dir(repo);
    for (name, _) in std::env::vars_os() {
        if name
            .to_string_lossy()
            .to_ascii_uppercase()
            .starts_with("GIT_")
        {
            command.env_remove(name);
        }
    }
    command
        .env("GIT_ALLOW_PROTOCOL", "")
        .env("GIT_NO_LAZY_FETCH", "1")
        .args(["--no-replace-objects", "--no-optional-locks", "--no-pager"]);
    command
}

fn git_output(repo: &Path, arguments: &[&str]) -> Result<Vec<u8>, String> {
    let output = git(repo)
        .args(arguments)
        .output()
        .map_err(|error| format!("cannot start Git: {error}"))?;
    if !output.status.success() {
        return Err(format!("git {} failed ({})", arguments[0], output.status));
    }
    Ok(output.stdout)
}

fn verify_seals(files: &BTreeMap<String, Vec<u8>>) -> Result<(), String> {
    for (path, expected) in [
        ("migration-manifest.json", MANIFEST_DIGEST),
        ("LICENSE", LICENSE_DIGEST),
    ] {
        let bytes = files
            .get(path)
            .ok_or_else(|| format!("sealed Context file missing: {path}"))?;
        if sha256::hex(bytes) != expected {
            return Err(format!("sealed Context digest differs: {path}"));
        }
    }

    let mut inventory = String::new();
    for (path, bytes) in files
        .iter()
        .filter(|(path, _)| path.starts_with("archive/"))
    {
        inventory.push_str(path);
        inventory.push(' ');
        inventory.push_str(&sha256::hex(bytes));
        inventory.push('\n');
    }
    if sha256::hex(inventory.as_bytes()) != ARCHIVE_DIGEST {
        return Err(
            "sealed Context archive inventory or content differs from the migration manifest"
                .into(),
        );
    }
    Ok(())
}

fn tree_blobs(encoded: &[u8]) -> Result<BTreeMap<String, String>, String> {
    let listing =
        std::str::from_utf8(encoded).map_err(|_| "Context tree contains a non-UTF-8 path")?;
    let listing = listing
        .strip_suffix('\0')
        .ok_or("missing or malformed Context tree")?;
    let mut paths = BTreeMap::new();
    let mut blobs = BTreeMap::new();
    for entry in listing.split('\0') {
        let (metadata, path) = entry
            .split_once('\t')
            .ok_or("malformed Context tree entry")?;
        let path = path
            .strip_prefix(CONTEXT_DIRECTORY)
            .and_then(|path| path.strip_prefix('/'))
            .ok_or("Git tree entry escaped the Context directory")?;
        let oid = metadata
            .strip_prefix("100644 blob ")
            .filter(|oid| is_object_id(oid))
            .ok_or_else(|| format!("Context entry is not a regular data file: {path:?}"))?;
        if path.split('/').any(|component| {
            component.is_empty()
                || component.starts_with('.')
                || component.ends_with('.')
                || !component
                    .bytes()
                    .all(|byte| byte.is_ascii_alphanumeric() || b"._-".contains(&byte))
        }) {
            return Err(format!("invalid Context path: {path:?}"));
        }
        for prefix in path
            .match_indices('/')
            .map(|(index, _)| &path[..index])
            .chain([path])
        {
            let entry = (prefix, prefix == path);
            if paths
                .insert(prefix.to_ascii_lowercase(), entry)
                .is_some_and(|prior| prior != entry)
            {
                return Err(format!("ambiguous Context path: {path:?}"));
            }
        }
        if blobs.insert(path.to_string(), oid.to_string()).is_some() {
            return Err(format!("duplicate Context path: {path:?}"));
        }
    }
    Ok(blobs)
}

fn read_blobs(
    repo: &Path,
    blobs: BTreeMap<String, String>,
) -> Result<BTreeMap<String, Vec<u8>>, String> {
    let mut child = git(repo)
        .args(["cat-file", "--batch"])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::null())
        .spawn()
        .map_err(|error| format!("cannot start Git blob reader: {error}"))?;
    let result = (|| {
        let mut requests = child.stdin.take().ok_or("missing Git blob input stream")?;
        let mut responses = BufReader::new(
            child
                .stdout
                .take()
                .ok_or("missing Git blob output stream")?,
        );
        let mut files = BTreeMap::new();
        for (path, oid) in blobs {
            let bytes = read_blob(&mut requests, &mut responses, &oid)
                .map_err(|error| format!("cannot read committed Context file {path}: {error}"))?;
            files.insert(path, bytes);
        }
        Ok(files)
    })();
    if result.is_err() {
        let _ = child.kill();
    }
    let status = child
        .wait()
        .map_err(|error| format!("cannot wait for Git blob reader: {error}"))?;
    if !status.success() && result.is_ok() {
        return Err(format!("Git blob reader failed ({status})"));
    }
    result
}

fn read_blob(
    requests: &mut impl Write,
    responses: &mut impl BufRead,
    oid: &str,
) -> Result<Vec<u8>, String> {
    writeln!(requests, "{oid}").map_err(|error| error.to_string())?;
    let mut line = String::new();
    responses
        .read_line(&mut line)
        .map_err(|error| error.to_string())?;
    let size: u64 = line
        .strip_suffix('\n')
        .and_then(|line| line.strip_prefix(oid))
        .and_then(|line| line.strip_prefix(" blob "))
        .and_then(|length| length.parse().ok())
        .ok_or("missing blob or invalid Git batch response")?;
    let mut bytes = Vec::new();
    responses
        .take(size)
        .read_to_end(&mut bytes)
        .map_err(|error| error.to_string())?;
    let mut delimiter = [0];
    if bytes.len() as u64 != size
        || responses.read_exact(&mut delimiter).is_err()
        || delimiter != *b"\n"
    {
        return Err("truncated blob or invalid Git batch delimiter".into());
    }
    Ok(bytes)
}

#[cfg(test)]
mod tests {
    use super::*;

    const PHASE_TWO: &str = "a0ba3a4d7ad0f8928ce0f7d34953fad27f1c1f98";

    fn repository() -> &'static Path {
        Path::new(env!("CARGO_MANIFEST_DIR"))
            .ancestors()
            .nth(2)
            .unwrap()
    }

    #[test]
    fn loads_exact_operational_and_archived_records_from_baseline() {
        let snapshot = load(repository(), PHASE_TWO).unwrap();

        assert_eq!(snapshot.revision, PHASE_TWO);
        assert_eq!(
            sha256::hex(&snapshot.files["tasks/nv-003.md"]),
            "156ffe7eecde536dce42e83886959af18eb715ed3a2a043b2100f6371db52a0c"
        );
        assert_eq!(
            sha256::hex(&snapshot.files["archive/tasks/nv-001.md"]),
            "60405f31141ee24f905065fd7912253903a4aa7e6c8796bf03c7dff6fedc0053"
        );
        assert_eq!(
            snapshot
                .files
                .keys()
                .filter(|path| path.starts_with("archive/"))
                .count(),
            22
        );
    }

    #[test]
    fn rejects_revision_selectors_and_full_noncommit_object_ids() {
        for revision in [
            "HEAD",
            "--all",
            "a0ba3a4",
            "f288702d2fa16d3cdf0035b15a9fcbc552cd88e7",
        ] {
            assert!(load(repository(), revision).is_err(), "accepted {revision}");
        }
    }

    #[test]
    fn seal_rejects_modified_archives_and_unapproved_inventory() {
        let snapshot = load(repository(), PHASE_TWO).unwrap();
        let mut files = snapshot.files;

        assert!(verify_seals(&files).is_ok());
        let original = files
            .insert(
                "archive/tasks/nv-001.md".into(),
                b"modified archive".to_vec(),
            )
            .unwrap();
        assert!(verify_seals(&files).unwrap_err().contains("archive"));
        files.insert("archive/tasks/nv-001.md".into(), original.clone());
        files.insert("archive/tasks/nv-999.md".into(), original);
        assert!(verify_seals(&files).unwrap_err().contains("archive"));
        files.remove("archive/tasks/nv-999.md");
        files.remove("archive/tasks/nv-001.md");
        assert!(verify_seals(&files).unwrap_err().contains("archive"));
    }

    #[test]
    fn rejects_symlinks_and_paths_that_escape_or_alias() {
        let oid = "f288702d2fa16d3cdf0035b15a9fcbc552cd88e7";
        for entry in [
            format!("120000 blob {oid}\tmanagement/context/link.md\0"),
            format!("100644 blob {oid}\tmanagement/context/../outside.md\0"),
            format!(
                "100644 blob {oid}\tmanagement/context/archive/one.md\0\
                     100644 blob {oid}\tmanagement/context/Archive/two.md\0"
            ),
            format!(
                "100644 blob {oid}\tmanagement/context/archive/one.md\0\
                     100644 blob {oid}\tmanagement/context/archive\0"
            ),
        ] {
            assert!(tree_blobs(entry.as_bytes()).is_err(), "accepted {entry:?}");
        }
    }
}
