//! Immutable Markdown generations for isolated fixtures. The active revision is a
//! single atomically replaced pointer. Local owner receipts authorize exact previews.

use crate::sha256::hex;
use std::collections::{BTreeMap, BTreeSet};
use std::fs::{self, File, Metadata, OpenOptions};
use std::io::{self, Read, Write};
use std::path::{Component, Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

const MARKER: &str = "FIXTURE";
const LOCK: &str = "WRITE-LOCK";
const CURRENT: &str = "CURRENT";
const PENDING: &str = "PENDING";
const APPROVALS: &str = "owner-approvals";
const GENERATIONS: &str = "generations";
const MANIFEST: &str = "MANIFEST";
const FORMAT: &str = "cirnet-fixture-transaction-v1";
const MAX_FILE_BYTES: usize = 8 * 1024 * 1024;
const LOCK_TIMEOUT: Duration = Duration::from_millis(500);

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Operation {
    Create,
    Edit,
    Transition,
}

impl Operation {
    fn name(self) -> &'static str {
        match self {
            Self::Create => "create",
            Self::Edit => "edit",
            Self::Transition => "transition",
        }
    }

    fn parse(value: &str) -> Option<Self> {
        match value {
            "create" => Some(Self::Create),
            "edit" => Some(Self::Edit),
            "transition" => Some(Self::Transition),
            _ => None,
        }
    }
}

#[derive(Clone, Debug)]
pub struct Change {
    pub path: String,
    pub operation: Operation,
    pub expected_digest: Option<String>,
    pub markdown: String,
}

#[derive(Clone, Debug)]
pub struct Request {
    pub expected_revision: String,
    /// A set applied atomically. Paths must be unique and preview order is lexical.
    pub changes: Vec<Change>,
}

#[derive(Debug)]
pub struct Snapshot {
    pub revision: String,
    pub records: BTreeMap<String, String>,
}

#[derive(Debug)]
pub struct Preview {
    pub digest: String,
    /// Exact bytes the fixture owner installs out of band under owner-approvals.
    pub authorization_text: String,
    pub text: String,
}

#[derive(Debug, Eq, PartialEq)]
pub struct ApplyResult {
    pub revision: String,
    pub already_applied: bool,
}

#[derive(Debug, Eq, PartialEq)]
pub enum Recovery {
    Clean,
    Committed,
    Discarded,
}

#[derive(Debug)]
pub struct FixtureStore {
    root: PathBuf,
    identity: String,
    lock: String,
}

#[derive(Clone, Debug, Eq, PartialEq)]
struct Audit {
    operation: Operation,
    old: Option<String>,
    new: String,
}

#[derive(Debug, Eq, PartialEq)]
struct Manifest {
    previous: Option<String>,
    approval: Option<String>,
    changes: BTreeMap<String, Audit>,
    records: BTreeMap<String, String>,
}

struct Prepared {
    records: BTreeMap<String, String>,
    preview: Preview,
}

type Records = BTreeMap<String, String>;
type Result<T> = std::result::Result<T, String>;

impl FixtureStore {
    /// Creates a new, absent fixture directory and seals the supplied initial records.
    pub fn init(root: &Path, records: Records) -> Result<Self> {
        platform::check_supported()?;
        let root = fixture_path(root)?;
        validate_records(&records)?;
        fs::create_dir(&root).map_err(|error| io_error(&root, error))?;
        for dir in [GENERATIONS, APPROVALS] {
            create_dir(&root.join(dir))?;
        }

        let identity = unique_id();
        let lock = unique_id();
        write_new(&root.join(LOCK), lock.as_bytes())?;
        let store = Self {
            root,
            identity,
            lock,
        };
        let manifest = Manifest {
            previous: None,
            approval: None,
            changes: BTreeMap::new(),
            records: digests(&records),
        };
        let revision = store.seal(&manifest, &records)?;
        store.write_pointer(CURRENT, &revision, false)?;

        // Publish the eligibility marker last. Incomplete initialization is never opened.
        let marker = format!(
            "{FORMAT}\n{}\n{}\n{}\n",
            root_binding(&store.root)?,
            store.identity,
            store.lock
        );
        write_new(&store.root.join(MARKER), marker.as_bytes())?;
        sync_dir(&store.root)?;
        sync_dir(store.root.parent().ok_or("fixture root has no parent")?)?;
        Ok(store)
    }

    /// Opens an existing store created at this exact fixture path.
    pub fn open(root: &Path) -> Result<Self> {
        let root = fixture_path(root)?;
        checked_dir(&root)?;
        let marker = read(&root.join(MARKER), 1024)?;
        let mut lines = marker.lines();
        let binding = root_binding(&root)?;
        if lines.next() != Some(FORMAT) || lines.next() != Some(binding.as_str()) {
            return Err("fixture marker does not match this path".into());
        }
        let identity = lines
            .next()
            .filter(|value| valid_digest(value))
            .ok_or("invalid fixture identity")?
            .to_owned();
        let lock = lines
            .next()
            .filter(|value| valid_digest(value))
            .ok_or("invalid fixture lock identity")?
            .to_owned();
        if lines.next().is_some() {
            return Err("invalid fixture marker".into());
        }
        checked_dir(&root.join(GENERATIONS))?;
        checked_dir(&root.join(APPROVALS))?;
        Ok(Self {
            root,
            identity,
            lock,
        })
    }

    pub fn snapshot(&self) -> Result<Snapshot> {
        let _lock = self.acquire()?;
        let (snapshot, _) = self.active()?;
        Ok(snapshot)
    }

    pub fn preview(
        &self,
        request: &Request,
        validate: impl Fn(&Records, &Records, &Request) -> Result<()>,
    ) -> Result<Preview> {
        let _lock = self.acquire()?;
        let (snapshot, _) = self.active()?;
        let changes = audit(request)?;
        Ok(self.prepare(snapshot, request, &changes, validate)?.preview)
    }

    /// Applies a request using a receipt already present in the fixture's approval directory.
    pub fn apply(
        &self,
        request: &Request,
        approval_id: &str,
        validate: impl Fn(&Records, &Records, &Request) -> Result<()>,
    ) -> Result<ApplyResult> {
        self.apply_inner(request, approval_id, validate, || Ok(()))
    }

    /// Finishes a durable pending commit or discards its intent if the owner removed approval.
    pub fn recover(&self) -> Result<Recovery> {
        let _lock = self.acquire()?;
        let recovery = self.recover_locked()?;
        if recovery == Recovery::Clean {
            self.active()?;
        }
        Ok(recovery)
    }

    fn apply_inner(
        &self,
        request: &Request,
        approval_id: &str,
        validate: impl Fn(&Records, &Records, &Request) -> Result<()>,
        after_prepare: impl FnOnce() -> Result<()>,
    ) -> Result<ApplyResult> {
        if !valid_approval(approval_id) {
            return Err("invalid fixture approval identifier".into());
        }
        let changes = audit(request)?;
        let _lock = self.acquire()?;
        self.recover_locked()?;
        let (snapshot, active) = self.active()?;

        if let Some(revision) =
            self.replay(&snapshot.revision, &active, request, &changes, approval_id)?
        {
            return Ok(ApplyResult {
                revision,
                already_applied: true,
            });
        }

        let prepared = self.prepare(snapshot, request, &changes, validate)?;
        if !self.check_receipt(approval_id, &prepared.preview.authorization_text)? {
            return Err("required fixture owner approval receipt is missing".into());
        }
        let manifest = Manifest {
            previous: Some(request.expected_revision.clone()),
            approval: Some(approval_id.to_owned()),
            changes,
            records: digests(&prepared.records),
        };
        let revision = self.seal(&manifest, &prepared.records)?;
        self.write_pointer(PENDING, &revision, false)?;
        after_prepare()?;
        if self.recover_locked()? != Recovery::Committed {
            return Err("the owner approval was removed before fixture publication".into());
        }
        Ok(ApplyResult {
            revision,
            already_applied: false,
        })
    }

    fn prepare(
        &self,
        snapshot: Snapshot,
        request: &Request,
        changes: &BTreeMap<String, Audit>,
        validate: impl Fn(&Records, &Records, &Request) -> Result<()>,
    ) -> Result<Prepared> {
        if snapshot.revision != request.expected_revision {
            return Err(
                "fixture revision conflict: preview again against the active revision".into(),
            );
        }

        let mut records = snapshot.records.clone();
        for change in &request.changes {
            let old = snapshot
                .records
                .get(&change.path)
                .map(|value| hex(value.as_bytes()));
            if old != change.expected_digest {
                return Err(format!("fixture content conflict for {}", change.path));
            }
            let new = &changes[&change.path].new;
            if old.as_ref() == Some(new) {
                return Err(format!("fixture change has no effect for {}", change.path));
            }
            records.insert(change.path.clone(), change.markdown.clone());
        }
        validate(&snapshot.records, &records, request)?;
        let scope = audit_scope(&self.identity, &snapshot.revision, changes);
        let digest = hex(scope.as_bytes());
        let mut text = format!("{scope}preview\t{digest}\n");
        for path in changes.keys() {
            if let Some(old) = snapshot.records.get(path) {
                write_preview_record(&mut text, "before", path, old);
            }
            let new = &records[path];
            write_preview_record(&mut text, "after", path, new);
        }
        let authorization_text = self.receipt(&digest);
        Ok(Prepared {
            records,
            preview: Preview {
                digest,
                authorization_text,
                text,
            },
        })
    }

    fn receipt(&self, digest: &str) -> String {
        format!(
            "cirnet-fixture-owner-approval-v1\nfixture={}\npreview={digest}\n",
            self.identity
        )
    }

    fn check_receipt(&self, approval: &str, expected: &str) -> Result<bool> {
        let directory = self.root.join(APPROVALS);
        checked_dir(&directory)?;
        let receipt = directory.join(format!("{approval}.txt"));
        if optional_file(&receipt)?.is_none() {
            return Ok(false);
        }
        if read(&receipt, 1024)? != expected {
            return Err("fixture owner approval receipt does not match the exact preview".into());
        }
        Ok(true)
    }

    fn replay(
        &self,
        active_revision: &str,
        active: &Manifest,
        request: &Request,
        changes: &BTreeMap<String, Audit>,
        approval: &str,
    ) -> Result<Option<String>> {
        let mut revision = active_revision.to_owned();
        let mut manifest = Some(active);
        loop {
            let historical;
            let current = if let Some(current) = manifest.take() {
                current
            } else {
                historical = self.read_manifest(&revision)?;
                &historical
            };
            let Some(previous) = &current.previous else {
                return Ok(None);
            };
            if previous == &request.expected_revision {
                if &current.changes == changes && current.approval.as_deref() == Some(approval) {
                    return Ok(Some(revision));
                }
                return Ok(None);
            }
            // Replay at the active base is a new request.
            if active_revision == request.expected_revision {
                return Ok(None);
            }
            revision.clone_from(previous);
        }
    }

    fn recover_locked(&self) -> Result<Recovery> {
        let pending = self.root.join(PENDING);
        if optional_file(&pending)?.is_none() {
            return Ok(Recovery::Clean);
        }
        let target = read_pointer(&pending)?;
        let (active, base) = self.active()?;
        let recovery = if active.revision == target {
            Recovery::Committed
        } else {
            let (_, staged) = self.generation(&target)?;
            if staged.previous.as_deref() != Some(active.revision.as_str()) {
                return Err(
                    "unresolved fixture conflict: pending commit has a different base".into(),
                );
            }
            staged.check_changes(&base.records)?;
            let approval = staged
                .approval
                .as_deref()
                .ok_or("pending fixture has no approval")?;
            let scope = audit_scope(&self.identity, &active.revision, &staged.changes);
            if self.check_receipt(approval, &self.receipt(&hex(scope.as_bytes())))? {
                if read_pointer(&self.root.join(CURRENT))? != active.revision {
                    return Err("fixture pointer changed while recovering pending commit".into());
                }
                self.write_pointer(CURRENT, &target, true)?;
                Recovery::Committed
            } else {
                Recovery::Discarded
            }
        };
        fs::remove_file(&pending).map_err(|error| io_error(&pending, error))?;
        sync_dir(&self.root)?;
        Ok(recovery)
    }

    fn acquire(&self) -> Result<File> {
        // Recheck the backing marker and ancestry for stores retained across calls.
        let current = Self::open(&self.root)?;
        if current.identity != self.identity || current.lock != self.lock {
            return Err("fixture was replaced after the handle was opened".into());
        }
        let lock_path = self.root.join(LOCK);
        checked_file(&lock_path)?;
        let mut lock = OpenOptions::new()
            .read(true)
            .write(true)
            .open(&lock_path)
            .map_err(|error| io_error(&lock_path, error))?;
        let contents = read_handle(&mut lock, 256, &lock_path)?;
        if contents != self.lock {
            return Err("fixture lock identity changed".into());
        }

        let start = Instant::now();
        while !platform::try_lock(&lock).map_err(|error| io_error(&lock_path, error))? {
            if start.elapsed() >= LOCK_TIMEOUT {
                return Err("fixture write lock timed out".into());
            }
            std::thread::sleep(Duration::from_millis(20));
        }
        // The operating system releases the lock on handle close or process exit.
        Ok(lock)
    }

    fn active(&self) -> Result<(Snapshot, Manifest)> {
        let revision = read_pointer(&self.root.join(CURRENT))?;
        self.generation(&revision)
    }

    fn generation_path(&self, revision: &str) -> Result<PathBuf> {
        if !valid_digest(revision) {
            return Err("invalid fixture generation revision".into());
        }
        let generations = self.root.join(GENERATIONS);
        checked_dir(&generations)?;
        let generation = generations.join(revision);
        checked_dir(&generation)?;
        Ok(generation)
    }

    fn read_manifest(&self, revision: &str) -> Result<Manifest> {
        let root = self.generation_path(revision)?;
        let text = read(&root.join(MANIFEST), MAX_FILE_BYTES)?;
        if hex(text.as_bytes()) != revision {
            return Err("fixture generation manifest integrity conflict".into());
        }
        Manifest::decode(&text, &self.identity)
    }

    fn generation(&self, revision: &str) -> Result<(Snapshot, Manifest)> {
        let manifest = self.read_manifest(revision)?;
        let generation = self.generation_path(revision)?;
        let files = generation.join("files");
        let mut records = BTreeMap::new();
        read_files(&files, "", &mut records)?;
        if digests(&records) != manifest.records {
            return Err("fixture generation content integrity conflict".into());
        }
        Ok((
            Snapshot {
                revision: revision.to_owned(),
                records,
            },
            manifest,
        ))
    }

    fn seal(&self, manifest: &Manifest, records: &Records) -> Result<String> {
        let serialized = manifest.encode(&self.identity);
        if serialized.len() > MAX_FILE_BYTES {
            return Err("fixture generation manifest is too large".into());
        }
        let revision = hex(serialized.as_bytes());
        let generations = self.root.join(GENERATIONS);
        checked_dir(&generations)?;
        let destination = generations.join(&revision);
        if let Some(metadata) = optional_metadata(&destination)? {
            if !metadata.is_dir() {
                return Err("fixture generation destination is not a directory".into());
            }
            let (_, existing) = self.generation(&revision)?;
            if &existing != manifest {
                return Err(
                    "fixture generation destination conflicts with prepared changes".into(),
                );
            }
            return Ok(revision);
        }

        // Unpublished temporary directories are never followed by readers or recovery.
        let temp = generations.join(format!(".prepare-{}", unique_id()));
        create_dir(&temp)?;
        let files = temp.join("files");
        create_dir(&files)?;
        let mut directories = BTreeSet::new();
        for (name, content) in records {
            let components = name.split('/').collect::<Vec<_>>();
            let mut directory = files.clone();
            for part in &components[..components.len() - 1] {
                directory.push(part);
                if directories.insert(directory.clone()) {
                    create_dir(&directory)?;
                }
            }
            write_new(&files.join(name), content.as_bytes())?;
        }
        for directory in directories.iter().rev() {
            sync_dir(directory)?;
        }
        sync_dir(&files)?;
        write_new(&temp.join(MANIFEST), serialized.as_bytes())?;
        sync_dir(&temp)?;
        platform::rename(&temp, &destination, false)
            .map_err(|error| io_error(&destination, error))?;
        sync_dir(&generations)?;
        Ok(revision)
    }

    fn write_pointer(&self, name: &str, revision: &str, replace: bool) -> Result<()> {
        let path = self.root.join(name);
        let exists = optional_file(&path)?.is_some();
        if exists != replace {
            return Err(format!("unexpected fixture pointer state at {name}"));
        }

        let temp = self.root.join(format!(".pointer-{}", unique_id()));
        write_new(&temp, format!("{revision}\n").as_bytes())?;
        platform::rename(&temp, &path, replace).map_err(|error| io_error(&path, error))?;
        sync_dir(&self.root)
    }
}

impl Manifest {
    fn encode(&self, fixture: &str) -> String {
        let previous = self.previous.as_deref().unwrap_or("-");
        let approval = self.approval.as_deref().unwrap_or("-");
        let mut text =
            format!("{FORMAT}\nfixture\t{fixture}\nprevious\t{previous}\napproval\t{approval}\n");
        write_audit(&mut text, &self.changes);
        for (path, digest) in &self.records {
            text.push_str(&format!("file\t{path}\t{digest}\n"));
        }
        text
    }

    fn decode(text: &str, fixture: &str) -> Result<Self> {
        let mut lines = text.lines();
        if lines.next() != Some(FORMAT)
            || lines.next().and_then(|line| line.strip_prefix("fixture\t")) != Some(fixture)
        {
            return Err("invalid fixture generation binding".into());
        }
        let previous = lines
            .next()
            .and_then(|line| line.strip_prefix("previous\t"))
            .ok_or("missing fixture predecessor")?;
        let approval = lines
            .next()
            .and_then(|line| line.strip_prefix("approval\t"))
            .ok_or("missing fixture approval provenance")?;
        let mut manifest = Self {
            previous: (previous != "-").then(|| previous.to_owned()),
            approval: (approval != "-").then(|| approval.to_owned()),
            changes: BTreeMap::new(),
            records: BTreeMap::new(),
        };
        for line in lines {
            let fields = line.split('\t').collect::<Vec<_>>();
            match fields.as_slice() {
                ["change", operation, path, old, new] => {
                    let operation =
                        Operation::parse(operation).ok_or("invalid fixture operation")?;
                    let change = Audit {
                        operation,
                        old: (*old != "-").then(|| (*old).to_owned()),
                        new: (*new).to_owned(),
                    };
                    if !valid_record_path(path)
                        || !valid_digest(new)
                        || !valid_before(operation, change.old.as_deref())
                        || manifest
                            .changes
                            .insert((*path).to_owned(), change)
                            .is_some()
                    {
                        return Err("invalid fixture generation audit".into());
                    }
                }
                ["file", path, digest] => {
                    if !valid_record_path(path)
                        || !valid_digest(digest)
                        || manifest
                            .records
                            .insert((*path).to_owned(), (*digest).to_owned())
                            .is_some()
                    {
                        return Err("invalid fixture record digest entry".into());
                    }
                }
                _ => return Err("invalid fixture generation entry".into()),
            }
        }
        match (&manifest.previous, &manifest.approval) {
            (None, None) if manifest.changes.is_empty() => {}
            (Some(previous), Some(approval))
                if valid_digest(previous)
                    && valid_approval(approval)
                    && !manifest.changes.is_empty() => {}
            _ => return Err("invalid fixture generation provenance".into()),
        }
        if manifest.encode(fixture) != text {
            return Err("noncanonical fixture generation manifest".into());
        }
        Ok(manifest)
    }

    fn check_changes(&self, base: &Records) -> Result<()> {
        let mut expected = base.clone();
        for (path, change) in &self.changes {
            if base.get(path) != change.old.as_ref() || change.old.as_ref() == Some(&change.new) {
                return Err("fixture pending generation conflicts with its predecessor".into());
            }
            expected.insert(path.clone(), change.new.clone());
        }
        if expected != self.records {
            return Err("fixture pending generation audit does not match its files".into());
        }
        Ok(())
    }
}

fn audit_scope(fixture: &str, revision: &str, changes: &BTreeMap<String, Audit>) -> String {
    let mut text = format!("cirnet-fixture-preview-v1\nfixture\t{fixture}\nrevision\t{revision}\n");
    write_audit(&mut text, changes);
    text
}

fn write_audit(text: &mut String, changes: &BTreeMap<String, Audit>) {
    for (path, value) in changes {
        let operation = value.operation.name();
        let old = value.old.as_deref().unwrap_or("-");
        text.push_str(&format!(
            "change\t{operation}\t{path}\t{old}\t{}\n",
            value.new
        ));
    }
}

fn write_preview_record(text: &mut String, stage: &str, path: &str, contents: &str) {
    text.push_str(&format!("\n{stage}\t{path}\t{} bytes\n", contents.len()));
    for character in contents.chars() {
        // Make terminal controls and directional overrides visible in an approval preview.
        if character == '\\' {
            text.push_str("\\\\");
        } else if character.is_control() && !matches!(character, '\n' | '\t')
            || matches!(character, '\u{202a}'..='\u{202e}' | '\u{2066}'..='\u{2069}')
        {
            text.extend(character.escape_unicode());
        } else {
            text.push(character);
        }
    }
    text.push('\n');
}

fn audit(request: &Request) -> Result<BTreeMap<String, Audit>> {
    if !valid_digest(&request.expected_revision) || request.changes.is_empty() {
        return Err("fixture mutation requires an exact revision and at least one change".into());
    }
    let mut changes = BTreeMap::new();
    for change in &request.changes {
        validate_record(&change.path, &change.markdown)?;
        if !valid_before(change.operation, change.expected_digest.as_deref()) {
            return Err(format!(
                "missing or invalid expected digest for {}",
                change.path
            ));
        }
        let entry = Audit {
            operation: change.operation,
            old: change.expected_digest.clone(),
            new: hex(change.markdown.as_bytes()),
        };
        if changes.insert(change.path.clone(), entry).is_some() {
            return Err(format!("duplicate fixture change for {}", change.path));
        }
    }
    Ok(changes)
}

fn digests(records: &Records) -> Records {
    records
        .iter()
        .map(|(path, contents)| (path.clone(), hex(contents.as_bytes())))
        .collect()
}

fn valid_before(operation: Operation, before: Option<&str>) -> bool {
    match operation {
        Operation::Create => before.is_none(),
        Operation::Edit | Operation::Transition => before.is_some_and(valid_digest),
    }
}

fn valid_digest(value: &str) -> bool {
    value.len() == 64
        && value
            .bytes()
            .all(|byte| matches!(byte, b'0'..=b'9' | b'a'..=b'f'))
}

fn valid_approval(value: &str) -> bool {
    value
        .bytes()
        .next()
        .is_some_and(|byte| byte.is_ascii_lowercase())
        && value.len() <= 64
        && portable_suffix(value, false)
        && !matches!(value, "con" | "prn" | "aux" | "nul")
        && !matches!(
            value.as_bytes(),
            [b'c', b'o', b'm', b'1'..=b'9'] | [b'l', b'p', b't', b'1'..=b'9']
        )
}

fn portable_suffix(suffix: &str, upper: bool) -> bool {
    !suffix.is_empty()
        && suffix.len() <= 64
        && suffix.bytes().all(|byte| {
            byte.is_ascii_digit()
                || byte == b'-'
                || if upper {
                    byte.is_ascii_uppercase()
                } else {
                    byte.is_ascii_lowercase()
                }
        })
}

fn valid_record_path(path: &str) -> bool {
    let parts = path.split('/').collect::<Vec<_>>();
    let (name, extension, prefix, upper) = match parts.as_slice() {
        ["planning", "projects" | "repositories" | "roadmaps" | "milestones" | "specs" | "plans", name] => {
            (*name, ".md", "FIX-", true)
        }
        ["tasks", name] => (*name, ".md", "fix-", false),
        ["evidence", name] => (*name, ".txt", "FIX-", true),
        ["receipts", name] if name.ends_with(".approval") => (*name, ".approval", "FIX-", true),
        ["receipts", name] => (*name, ".acceptance", "FIX-", true),
        _ => return false,
    };
    name.strip_suffix(extension)
        .and_then(|stem| stem.strip_prefix(prefix))
        .is_some_and(|suffix| portable_suffix(suffix, upper))
}

fn validate_record(path: &str, content: &str) -> Result<()> {
    if !valid_record_path(path) {
        return Err(format!(
            "path is outside the synthetic fixture schema: {path:?}"
        ));
    }
    if content.len() > MAX_FILE_BYTES || content.contains('\0') {
        return Err(format!("invalid fixture content for {path}"));
    }
    Ok(())
}

fn validate_records(records: &Records) -> Result<()> {
    for (path, content) in records {
        validate_record(path, content)?;
    }
    Ok(())
}

fn read_files(root: &Path, prefix: &str, records: &mut Records) -> Result<()> {
    checked_dir(root)?;
    let entries = fs::read_dir(root).map_err(|error| io_error(root, error))?;
    for entry in entries {
        let entry = entry.map_err(|error| io_error(root, error))?;
        let name = entry
            .file_name()
            .into_string()
            .map_err(|_| "non-UTF-8 fixture path")?;
        let relative = format!("{prefix}{name}");
        let path = entry.path();
        let metadata = metadata(&path)?;
        if metadata.is_dir() {
            match relative.as_str() {
                "planning"
                | "tasks"
                | "evidence"
                | "receipts"
                | "planning/projects"
                | "planning/repositories"
                | "planning/roadmaps"
                | "planning/milestones"
                | "planning/specs"
                | "planning/plans" => {
                    read_files(&path, &format!("{relative}/"), records)?;
                }
                _ => {
                    return Err(format!(
                        "unexpected directory in sealed fixture generation: {relative}"
                    ))
                }
            }
        } else {
            if !valid_record_path(&relative) {
                return Err(format!(
                    "unexpected path in sealed fixture generation: {relative}"
                ));
            }
            let content = read(&path, MAX_FILE_BYTES)?;
            validate_record(&relative, &content)?;
            records.insert(relative, content);
        }
    }
    Ok(())
}

fn read_pointer(path: &Path) -> Result<String> {
    let text = read(path, 128)?;
    text.strip_suffix('\n')
        .filter(|digest| valid_digest(digest))
        .map(str::to_owned)
        .ok_or_else(|| format!("invalid fixture pointer at {}", path.display()))
}

fn fixture_path(path: &Path) -> Result<PathBuf> {
    if path.components().any(|part| part == Component::ParentDir) {
        return Err("fixture path contains parent traversal".into());
    }
    #[cfg(windows)]
    if !path.is_absolute()
        && (path.has_root() || matches!(path.components().next(), Some(Component::Prefix(_))))
    {
        return Err("fixture path contains a drive-relative or rooted-relative path".into());
    }
    let name = path
        .file_name()
        .and_then(|name| name.to_str())
        .ok_or("missing fixture directory name")?;
    if !name
        .strip_prefix("fixture-")
        .is_some_and(|suffix| portable_suffix(suffix, false))
    {
        return Err("fixture directory name must have the form fixture-<lowercase-name>".into());
    }
    let parent = path
        .parent()
        .filter(|parent| !parent.as_os_str().is_empty())
        .unwrap_or(Path::new("."));
    let parent = if parent.is_absolute() {
        parent.to_path_buf()
    } else {
        std::env::current_dir()
            .map_err(|error| io_error(parent, error))?
            .join(parent)
    };
    #[cfg(windows)]
    if let Some(Component::Prefix(prefix)) = parent.components().next() {
        use std::path::Prefix;
        if !matches!(prefix.kind(), Prefix::Disk(_) | Prefix::VerbatimDisk(_)) {
            return Err("fixture path must be on a local drive".into());
        }
    }
    for ancestor in parent.ancestors().collect::<Vec<_>>().into_iter().rev() {
        // A Windows drive/UNC prefix on its own is not a directory component.
        if ancestor.has_root() {
            checked_dir(ancestor)?;
        }
    }
    let canonical = fs::canonicalize(&parent).map_err(|error| io_error(&parent, error))?;
    Ok(canonical.join(name))
}

fn root_binding(path: &Path) -> Result<String> {
    let path = path.to_str().ok_or("fixture path must be UTF-8")?;
    Ok(hex(path.as_bytes()))
}

fn unique_id() -> String {
    static NEXT: AtomicU64 = AtomicU64::new(0);
    let time = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_nanos();
    let count = NEXT.fetch_add(1, Ordering::Relaxed);
    hex(format!("{}:{time}:{count}", std::process::id()).as_bytes())
}

fn unsafe_link(metadata: &Metadata) -> bool {
    #[cfg(windows)]
    {
        use std::os::windows::fs::MetadataExt;
        const REPARSE_POINT: u32 = 0x400;
        metadata.file_type().is_symlink() || metadata.file_attributes() & REPARSE_POINT != 0
    }
    #[cfg(not(windows))]
    {
        metadata.file_type().is_symlink()
    }
}

fn optional_metadata(path: &Path) -> Result<Option<Metadata>> {
    match fs::symlink_metadata(path) {
        Ok(metadata) if unsafe_link(&metadata) => Err(format!(
            "fixture path is a symlink or reparse point: {}",
            path.display()
        )),
        Ok(metadata) => Ok(Some(metadata)),
        Err(error) if error.kind() == io::ErrorKind::NotFound => Ok(None),
        Err(error) => Err(io_error(path, error)),
    }
}

fn metadata(path: &Path) -> Result<Metadata> {
    optional_metadata(path)?.ok_or_else(|| format!("missing fixture path: {}", path.display()))
}

fn checked_dir(path: &Path) -> Result<()> {
    if !metadata(path)?.is_dir() {
        return Err(format!(
            "fixture path is not a directory: {}",
            path.display()
        ));
    }
    Ok(())
}

fn optional_file(path: &Path) -> Result<Option<Metadata>> {
    match optional_metadata(path)? {
        Some(metadata) if !metadata.is_file() => Err(format!(
            "fixture path is not a regular file: {}",
            path.display()
        )),
        metadata => Ok(metadata),
    }
}

fn checked_file(path: &Path) -> Result<()> {
    optional_file(path)?.ok_or_else(|| format!("missing fixture file: {}", path.display()))?;
    Ok(())
}

fn read(path: &Path, limit: usize) -> Result<String> {
    checked_file(path)?;
    let mut file = File::open(path).map_err(|error| io_error(path, error))?;
    read_handle(&mut file, limit, path)
}

fn read_handle(file: &mut File, limit: usize, path: &Path) -> Result<String> {
    let mut bytes = Vec::new();
    file.take(limit as u64 + 1)
        .read_to_end(&mut bytes)
        .map_err(|error| io_error(path, error))?;
    if bytes.len() > limit {
        return Err(format!(
            "fixture file exceeds size limit: {}",
            path.display()
        ));
    }
    String::from_utf8(bytes).map_err(|_| format!("fixture file is not UTF-8: {}", path.display()))
}

fn write_new(path: &Path, bytes: &[u8]) -> Result<()> {
    let mut file = OpenOptions::new()
        .write(true)
        .create_new(true)
        .open(path)
        .map_err(|error| io_error(path, error))?;
    file.write_all(bytes)
        .and_then(|()| file.sync_all())
        .map_err(|error| io_error(path, error))
}

fn create_dir(path: &Path) -> Result<()> {
    fs::create_dir(path).map_err(|error| io_error(path, error))
}

#[cfg(unix)]
fn sync_dir(path: &Path) -> Result<()> {
    File::open(path)
        .and_then(|directory| directory.sync_all())
        .map_err(|error| io_error(path, error))
}

#[cfg(not(unix))]
fn sync_dir(_path: &Path) -> Result<()> {
    // Windows publishes names with MOVEFILE_WRITE_THROUGH and flushes every staged file.
    Ok(())
}

fn io_error(path: &Path, error: io::Error) -> String {
    format!("fixture I/O at {}: {error}", path.display())
}

#[cfg(unix)]
mod platform {
    use super::*;
    use std::os::fd::AsRawFd;

    unsafe extern "C" {
        fn flock(fd: std::ffi::c_int, operation: std::ffi::c_int) -> std::ffi::c_int;
    }

    pub fn check_supported() -> Result<()> {
        Ok(())
    }

    pub fn try_lock(file: &File) -> io::Result<bool> {
        const LOCK_EXCLUSIVE: std::ffi::c_int = 2;
        const LOCK_IMMEDIATE: std::ffi::c_int = 4;
        // SAFETY: The descriptor belongs to a live File and the flags request a non-blocking lock.
        if unsafe { flock(file.as_raw_fd(), LOCK_EXCLUSIVE | LOCK_IMMEDIATE) } == 0 {
            return Ok(true);
        }
        let error = io::Error::last_os_error();
        match error.kind() {
            io::ErrorKind::WouldBlock | io::ErrorKind::Interrupted => Ok(false),
            _ => Err(error),
        }
    }

    pub fn rename(source: &Path, destination: &Path, _replace: bool) -> io::Result<()> {
        fs::rename(source, destination)
    }
}

#[cfg(windows)]
mod platform {
    use super::*;
    use std::ffi::c_void;
    use std::os::windows::ffi::OsStrExt;
    use std::os::windows::io::AsRawHandle;

    #[repr(C)]
    struct Overlapped {
        internal: usize,
        internal_high: usize,
        offset: u32,
        offset_high: u32,
        event: *mut c_void,
    }

    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn LockFileEx(
            file: *mut c_void,
            flags: u32,
            reserved: u32,
            low: u32,
            high: u32,
            overlapped: *mut Overlapped,
        ) -> i32;
        fn MoveFileExW(source: *const u16, destination: *const u16, flags: u32) -> i32;
    }

    pub fn check_supported() -> Result<()> {
        Ok(())
    }

    pub fn try_lock(file: &File) -> io::Result<bool> {
        const FAIL_IMMEDIATELY: u32 = 1;
        const EXCLUSIVE: u32 = 2;
        const LOCK_VIOLATION: i32 = 33;
        let mut overlapped = Overlapped {
            internal: 0,
            internal_high: 0,
            offset: 1024,
            offset_high: 0,
            event: std::ptr::null_mut(),
        };
        // SAFETY: The file handle is live and synchronous. The initialized OVERLAPPED
        // specifies a byte beyond the readable lock identity and lives through the call.
        let locked = unsafe {
            LockFileEx(
                file.as_raw_handle(),
                FAIL_IMMEDIATELY | EXCLUSIVE,
                0,
                1,
                0,
                &mut overlapped,
            )
        };
        if locked != 0 {
            return Ok(true);
        }
        let error = io::Error::last_os_error();
        if error.raw_os_error() == Some(LOCK_VIOLATION) {
            return Ok(false);
        }
        Err(error)
    }

    pub fn rename(source: &Path, destination: &Path, replace: bool) -> io::Result<()> {
        const REPLACE_EXISTING: u32 = 1;
        const WRITE_THROUGH: u32 = 8;
        let source = wide_path(source)?;
        let destination = wide_path(destination)?;
        let flags = WRITE_THROUGH | if replace { REPLACE_EXISTING } else { 0 };
        // SAFETY: Both UTF-16 buffers are terminated and remain live throughout the call.
        if unsafe { MoveFileExW(source.as_ptr(), destination.as_ptr(), flags) } != 0 {
            return Ok(());
        }
        Err(io::Error::last_os_error())
    }

    fn wide_path(path: &Path) -> io::Result<Vec<u16>> {
        let mut path = path.as_os_str().encode_wide().collect::<Vec<_>>();
        if path.contains(&0) {
            return Err(io::Error::new(
                io::ErrorKind::InvalidInput,
                "fixture path contains NUL",
            ));
        }
        path.push(0);
        Ok(path)
    }
}

#[cfg(not(any(unix, windows)))]
mod platform {
    use super::*;

    pub fn check_supported() -> Result<()> {
        Err("fixture transactions require Windows or Unix file locks".into())
    }

    pub fn try_lock(_file: &File) -> io::Result<bool> {
        Err(io::ErrorKind::Unsupported.into())
    }

    pub fn rename(_source: &Path, _destination: &Path, _replace: bool) -> io::Result<()> {
        Err(io::ErrorKind::Unsupported.into())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    struct TestRoot(PathBuf);

    impl TestRoot {
        fn new() -> Self {
            let now = std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH)
                .unwrap()
                .as_nanos();
            Self(
                std::env::temp_dir()
                    .join(format!("fixture-transaction-{}-{now}", std::process::id())),
            )
        }
    }

    impl Drop for TestRoot {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }

    fn create_request(revision: String) -> Request {
        Request {
            expected_revision: revision,
            changes: vec![
                Change {
                    path: "tasks/fix-one.md".into(),
                    operation: Operation::Create,
                    expected_digest: None,
                    markdown: "# First fixture task\n".into(),
                },
                Change {
                    path: "tasks/fix-two.md".into(),
                    operation: Operation::Create,
                    expected_digest: None,
                    markdown: "# Second fixture task\n".into(),
                },
            ],
        }
    }

    fn approve(root: &Path, preview: &Preview, id: &str) {
        fs::write(
            root.join("owner-approvals").join(format!("{id}.txt")),
            &preview.authorization_text,
        )
        .unwrap();
    }

    #[test]
    fn only_the_owner_receipt_for_the_exact_fixture_preview_allows_apply() {
        let root = TestRoot::new();
        let store = FixtureStore::init(&root.0, BTreeMap::new()).unwrap();
        let before = store.snapshot().unwrap();
        let request = create_request(before.revision.clone());
        let preview = store.preview(&request, |_, _, _| Ok(())).unwrap();
        assert!(valid_digest(&preview.digest));
        assert!(preview
            .text
            .contains("after\ttasks/fix-one.md\t21 bytes\n# First fixture task\n"));
        assert!(preview
            .text
            .contains("after\ttasks/fix-two.md\t22 bytes\n# Second fixture task\n"));

        assert!(store.apply(&request, "owner", |_, _, _| Ok(())).is_err());
        assert_eq!(store.snapshot().unwrap().revision, before.revision);
        approve(&root.0, &preview, "owner");

        let mut modified = request.clone();
        modified.changes[0].markdown.push_str("Unauthorized edit");
        assert!(store.apply(&modified, "owner", |_, _, _| Ok(())).is_err());
        let other_root = TestRoot::new();
        let other = FixtureStore::init(&other_root.0, BTreeMap::new()).unwrap();
        approve(&other_root.0, &preview, "owner");
        let elsewhere = create_request(other.snapshot().unwrap().revision);
        assert!(other.apply(&elsewhere, "owner", |_, _, _| Ok(())).is_err());

        let applied = store.apply(&request, "owner", |_, _, _| Ok(())).unwrap();
        assert!(!applied.already_applied);
        let after = store.snapshot().unwrap();
        assert_eq!(after.revision, applied.revision);
        assert_eq!(after.records["tasks/fix-one.md"], "# First fixture task\n");
        assert_eq!(after.records["tasks/fix-two.md"], "# Second fixture task\n");

        let reopened = FixtureStore::open(&root.0).unwrap();
        let replay = reopened.apply(&request, "owner", |_, _, _| Ok(())).unwrap();
        assert!(replay.already_applied);
        assert_eq!(replay.revision, after.revision);
        assert!(reopened
            .apply(&modified, "owner", |_, _, _| Ok(()))
            .is_err());
        assert_eq!(reopened.snapshot().unwrap().records, after.records);
    }

    #[test]
    fn content_conflicts_and_validator_failures_leave_active_records_unchanged() {
        let root = TestRoot::new();
        let store = FixtureStore::init(&root.0, BTreeMap::new()).unwrap();
        let before = store.snapshot().unwrap();
        let request = create_request(before.revision.clone());
        let preview = store.preview(&request, |_, _, _| Ok(())).unwrap();
        approve(&root.0, &preview, "owner");
        assert!(store
            .apply(&request, "owner", |_, _, _| Err("invalid graph".into()))
            .unwrap_err()
            .contains("invalid graph"));
        assert_eq!(store.snapshot().unwrap().revision, before.revision);

        store.apply(&request, "owner", |_, _, _| Ok(())).unwrap();
        let active = store.snapshot().unwrap();
        let malformed_requests = [
            Change {
                path: "tasks/fix-one.md".into(),
                operation: Operation::Create,
                expected_digest: None,
                markdown: "# Existing title\n".into(),
            },
            Change {
                path: "tasks/fix-one.md".into(),
                operation: Operation::Edit,
                expected_digest: Some("a".repeat(64)),
                markdown: "# Conflicting title\n".into(),
            },
            Change {
                path: "tasks/../fix-outside.md".into(),
                operation: Operation::Create,
                expected_digest: None,
                markdown: "# Escaped path\n".into(),
            },
            Change {
                path: "archive/fix-one.md".into(),
                operation: Operation::Create,
                expected_digest: None,
                markdown: "# Sealed history\n".into(),
            },
        ];
        for change in malformed_requests {
            let invalid = Request {
                expected_revision: active.revision.clone(),
                changes: vec![change],
            };
            assert!(store.preview(&invalid, |_, _, _| Ok(())).is_err());
        }

        let live = root
            .0
            .join("generations")
            .join(&active.revision)
            .join("files/tasks/fix-one.md");
        fs::write(&live, "# External bytes\n").unwrap();
        assert!(store.snapshot().is_err());
        assert!(store.apply(&request, "owner", |_, _, _| Ok(())).is_err());
        assert_eq!(fs::read_to_string(live).unwrap(), "# External bytes\n");
    }

    #[test]
    fn recovery_publishes_a_whole_prepared_generation_once() {
        let root = TestRoot::new();
        let store = FixtureStore::init(&root.0, BTreeMap::new()).unwrap();
        let initial = store.snapshot().unwrap();
        let request = create_request(initial.revision.clone());
        let preview = store.preview(&request, |_, _, _| Ok(())).unwrap();
        approve(&root.0, &preview, "owner");
        let failure = store.apply_inner(
            &request,
            "owner",
            |_, _, _| Ok(()),
            || Err("simulated interruption".into()),
        );
        assert_eq!(failure.unwrap_err(), "simulated interruption");

        let reopened = FixtureStore::open(&root.0).unwrap();
        let pending = reopened.snapshot().unwrap();
        assert_eq!(pending.revision, initial.revision);
        assert!(pending.records.is_empty());
        assert_eq!(reopened.recover().unwrap(), Recovery::Committed);
        let applied = reopened.snapshot().unwrap();
        assert_eq!(applied.records.len(), 2);
        assert_eq!(
            applied.records["tasks/fix-two.md"],
            "# Second fixture task\n"
        );

        // A process can also stop after moving CURRENT but before clearing PENDING.
        reopened
            .write_pointer(PENDING, &applied.revision, false)
            .unwrap();
        fs::remove_file(root.0.join(APPROVALS).join("owner.txt")).unwrap();
        assert_eq!(reopened.recover().unwrap(), Recovery::Committed);
        assert_eq!(reopened.recover().unwrap(), Recovery::Clean);
        let retry = reopened.apply(&request, "owner", |_, _, _| Ok(())).unwrap();
        assert!(retry.already_applied);
        assert_eq!(retry.revision, applied.revision);

        let next = Request {
            expected_revision: applied.revision.clone(),
            changes: vec![Change {
                path: "tasks/fix-one.md".into(),
                operation: Operation::Transition,
                expected_digest: Some(hex(b"# First fixture task\n")),
                markdown: "# First fixture task transitioned\n".into(),
            }],
        };
        let preview = reopened.preview(&next, |_, _, _| Ok(())).unwrap();
        approve(&root.0, &preview, "owner-next");
        let next = reopened
            .apply(&next, "owner-next", |_, _, _| Ok(()))
            .unwrap();
        assert!(!next.already_applied);
        let earlier = reopened.apply(&request, "owner", |_, _, _| Ok(())).unwrap();
        assert!(earlier.already_applied);
        assert_eq!(earlier.revision, applied.revision);
        assert_eq!(reopened.snapshot().unwrap().revision, next.revision);
    }

    #[test]
    fn recovery_requires_the_receipt_until_publication() {
        let root = TestRoot::new();
        let store = FixtureStore::init(&root.0, BTreeMap::new()).unwrap();
        let initial = store.snapshot().unwrap();
        let request = create_request(initial.revision.clone());
        let preview = store.preview(&request, |_, _, _| Ok(())).unwrap();
        approve(&root.0, &preview, "owner");
        let _ = store.apply_inner(
            &request,
            "owner",
            |_, _, _| Ok(()),
            || Err("simulated interruption".into()),
        );

        let receipt = root.0.join(APPROVALS).join("owner.txt");
        fs::write(&receipt, b"unrelated replacement").unwrap();
        assert!(store.recover().is_err());
        assert_eq!(store.snapshot().unwrap().revision, initial.revision);
        fs::remove_file(&receipt).unwrap();
        assert_eq!(store.recover().unwrap(), Recovery::Discarded);
        assert_eq!(store.recover().unwrap(), Recovery::Clean);
        assert!(store.snapshot().unwrap().records.is_empty());
    }

    #[test]
    fn recovery_refuses_to_overwrite_an_external_change_to_the_base() {
        let root = TestRoot::new();
        let mut seed = BTreeMap::new();
        seed.insert("tasks/fix-seed.md".into(), "# Seed fixture task\n".into());
        let store = FixtureStore::init(&root.0, seed).unwrap();
        let initial = store.snapshot().unwrap();
        let request = create_request(initial.revision.clone());
        let preview = store.preview(&request, |_, _, _| Ok(())).unwrap();
        approve(&root.0, &preview, "owner");
        let live = root
            .0
            .join(GENERATIONS)
            .join(&initial.revision)
            .join("files/tasks/fix-seed.md");
        let failure = store.apply_inner(
            &request,
            "owner",
            |_, _, _| Ok(()),
            || {
                fs::write(&live, "# Changed outside the engine\n").unwrap();
                Ok(())
            },
        );
        assert!(failure.is_err());
        assert!(store.recover().is_err());
        assert_eq!(
            read_pointer(&root.0.join(CURRENT)).unwrap(),
            initial.revision
        );
        assert_eq!(
            fs::read_to_string(live).unwrap(),
            "# Changed outside the engine\n"
        );
        assert!(root.0.join(PENDING).is_file());
    }

    const CHILD_FIXTURE: &str = "CIRNET_FIXTURE_LOCK_TEST_ROOT";

    #[test]
    fn lock_test_child_process() {
        let Some(path) = std::env::var_os(CHILD_FIXTURE) else {
            return;
        };
        let root = PathBuf::from(path);
        let fixture = FixtureStore::open(&root).unwrap();
        let _lock = fixture.acquire().unwrap();
        fs::write(root.join("LOCK-READY"), b"ready").unwrap();
        let start = Instant::now();
        while !root.join("LOCK-EXIT").exists() && start.elapsed() < Duration::from_secs(10) {
            std::thread::sleep(Duration::from_millis(20));
        }
        // Simulate termination without Rust destructors releasing the file handle.
        std::process::exit(0);
    }

    #[test]
    fn a_process_holding_the_lock_bounds_writes_and_exit_releases_it() {
        use std::process::{Command, Stdio};

        let root = TestRoot::new();
        let store = FixtureStore::init(&root.0, BTreeMap::new()).unwrap();
        let request = create_request(store.snapshot().unwrap().revision);
        let preview = store.preview(&request, |_, _, _| Ok(())).unwrap();
        approve(&root.0, &preview, "owner");
        let (_, module) = module_path!().split_once("::").unwrap();
        let mut child = Command::new(std::env::current_exe().unwrap())
            .args(["--exact", &format!("{module}::lock_test_child_process")])
            .env(CHILD_FIXTURE, &root.0)
            .stdout(Stdio::null())
            .spawn()
            .unwrap();
        let start = Instant::now();
        while !root.0.join("LOCK-READY").exists() && start.elapsed() < Duration::from_secs(5) {
            assert!(
                child.try_wait().unwrap().is_none(),
                "lock test child exited before acquisition"
            );
            std::thread::sleep(Duration::from_millis(20));
        }
        assert!(
            root.0.join("LOCK-READY").exists(),
            "lock test child never acquired the lock"
        );
        let start = Instant::now();
        let blocked = store
            .apply(&request, "owner", |_, _, _| Ok(()))
            .unwrap_err();
        assert!(blocked.contains("lock timed out"), "{blocked}");
        assert!(start.elapsed() < Duration::from_secs(3));
        fs::write(root.0.join("LOCK-EXIT"), b"exit").unwrap();
        assert!(child.wait().unwrap().success());
        assert!(store.snapshot().unwrap().records.is_empty());
        let result = store.apply(&request, "owner", |_, _, _| Ok(())).unwrap();
        assert!(!result.already_applied);
        assert_eq!(store.snapshot().unwrap().records.len(), 2);
    }

    #[cfg(unix)]
    #[test]
    fn symlinked_approval_and_generation_paths_are_rejected() {
        use std::os::unix::fs::symlink;

        let root = TestRoot::new();
        let store = FixtureStore::init(&root.0, BTreeMap::new()).unwrap();
        let request = create_request(store.snapshot().unwrap().revision);
        let preview = store.preview(&request, |_, _, _| Ok(())).unwrap();
        let outside = TestRoot::new();
        fs::create_dir(&outside.0).unwrap();
        let outside_approval = outside.0.join("owner.txt");
        fs::write(&outside_approval, &preview.authorization_text).unwrap();
        let receipt = root.0.join(APPROVALS).join("owner.txt");
        symlink(&outside_approval, &receipt).unwrap();
        assert!(store.apply(&request, "owner", |_, _, _| Ok(())).is_err());
        assert_eq!(
            fs::read_to_string(outside_approval).unwrap(),
            preview.authorization_text
        );

        let active = store.snapshot().unwrap();
        let files = root.0.join(GENERATIONS).join(active.revision).join("files");
        symlink(&outside.0, files.join("tasks")).unwrap();
        assert!(store.snapshot().is_err());
    }
}
