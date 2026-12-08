use cirnet_task_engine_poc::fixture;
use cirnet_task_engine_poc::planning::Catalog;
use cirnet_task_engine_poc::quality;
use cirnet_task_engine_poc::queries::{envelope, query, Value};
use cirnet_task_engine_poc::snapshot;
use cirnet_task_engine_poc::transaction::{Change, FixtureStore, Operation, Request};
use std::{
    collections::BTreeMap,
    env, fs,
    path::{Path, PathBuf},
    process::ExitCode,
    sync::atomic::AtomicBool,
};

static SNAPSHOT_CANCELLED: AtomicBool = AtomicBool::new(false);

#[cfg(unix)]
fn install_snapshot_cancellation() -> Result<(), String> {
    use std::{ffi::c_int, sync::atomic::Ordering};
    unsafe extern "C" {
        fn signal(number: c_int, handler: usize) -> usize;
    }
    extern "C" fn cancel(_number: c_int) {
        SNAPSHOT_CANCELLED.store(true, Ordering::Release);
    }
    // The async signal handler only sets an atomic flag. The snapshot
    // supervisor terminates and reaps the owned Git process group.
    for number in [2, 15] {
        if unsafe { signal(number, cancel as *const () as usize) } == usize::MAX {
            return Err("cannot install Git snapshot cancellation handler".to_owned());
        }
    }
    Ok(())
}

#[cfg(not(unix))]
fn install_snapshot_cancellation() -> Result<(), String> {
    // Windows Git subprocesses are in kill-on-close Jobs. Process exit
    // closes the owning handles even during console interruption.
    Ok(())
}

const USAGE: &str = "\
cirnet-task [--json] --repo PATH --rev FULL_COMMIT [--bind ID PATH]... COMMAND
cirnet-task [--json] --fixture PATH COMMAND
cirnet-task [--json] fixture-init PATH [--execution-bases RULES_COMMIT CONSUMER_COMMIT]

cirnet-task [--json] quality tools | quality aggregate CHECK_RESULT...

Queries:
  project | bindings | roadmap | milestones | specs | plans | plan ID
  tasks [--state STATE] | task ID | record ID | ready | blocked | in-review
  explain ID | next | context ID | execution | validate

Synthetic fixture operations (under the OS temporary directory):
  preview REV (create|edit|transition PATH EXPECTED_SHA256_OR_NONE INPUT_FILE)+
  apply REV APPROVAL_ID (create|edit|transition PATH EXPECTED_SHA256_OR_NONE INPUT_FILE)+
  recover";

fn main() -> ExitCode {
    let mut input: Vec<String> = env::args().skip(1).collect();
    let json = input.first().is_some_and(|arg| arg == "--json");
    if json {
        input.remove(0);
    }
    let args: Vec<_> = input.iter().map(String::as_str).collect();
    if matches!(args.as_slice(), [] | ["--help"] | ["-h"]) {
        println!("{USAGE}");
        return ExitCode::SUCCESS;
    }
    let result = match run(&args) {
        Ok(result) => result,
        Err(error) => {
            if json {
                let result = Value::object([
                    ("schemaVersion", Value::Count(1)),
                    ("error", Value::text(error)),
                ]);
                let mut output = String::new();
                result.json(&mut output);
                eprintln!("{output}");
            } else {
                eprintln!("cirnet-task: {error}");
            }
            return ExitCode::from(2);
        }
    };
    let mut output = String::new();
    if json {
        result.json(&mut output);
        println!("{output}");
    } else {
        result.human(&mut output, 0);
        print!("{output}");
    }
    ExitCode::SUCCESS
}

fn run(args: &[&str]) -> Result<Value, String> {
    match args {
        ["quality", command @ ..] => quality::query(command),
        ["--repo", root, "--rev", revision, command @ ..] => {
            install_snapshot_cancellation()?;
            let store = snapshot::load_with_cancel(Path::new(root), revision, &SNAPSHOT_CANCELLED)?;
            let catalog = Catalog::load(&store.revision, &store.files, false)?;
            let mut command = command;
            let mut bindings = BTreeMap::new();
            while let ["--bind", id, root, rest @ ..] = command {
                let record = catalog
                    .records
                    .get(*id)
                    .filter(|r| r.kind == cirnet_task_engine_poc::planning::Kind::Repository)
                    .ok_or_else(|| format!("unknown repository binding {id}"))?;
                let verified = snapshot::verify_binding_with_cancel(
                    Path::new(root),
                    record.fields["origin"],
                    record.fields["revision"],
                    &SNAPSHOT_CANCELLED,
                )?;
                if bindings.insert(*id, verified).is_some() {
                    return Err(format!("duplicate repository binding {id}"));
                }
                command = rest;
            }
            Ok(envelope(
                &store.revision,
                false,
                query(&catalog, &bindings, command)?,
            ))
        }
        ["fixture-init", root, tail @ ..] => {
            let bases = match tail {
                [] => None,
                ["--execution-bases", rules, consumer] => Some([*rules, *consumer]),
                _ => return Err("fixture-init expects zero or two execution revisions".to_owned()),
            };
            let path = fixture_path(root)?;
            let records = fixture::execution_records(bases)?;
            Catalog::load("initial", &fixture::bytes(&records), true)?;
            let store = FixtureStore::init(&path, records)?;
            let snapshot = store.snapshot()?;
            Ok(envelope(
                &snapshot.revision,
                true,
                Value::object([
                    ("root", Value::text(path.to_string_lossy())),
                    ("status", Value::text("initialized")),
                ]),
            ))
        }
        ["--fixture", root, command @ ..] => {
            let path = fixture_path(root)?;
            fixture_command(&FixtureStore::open(&path)?, command)
        }
        _ => Err(
            "specify an exact committed snapshot or a synthetic fixture (see --help)".to_owned(),
        ),
    }
}

fn fixture_path(input: &str) -> Result<PathBuf, String> {
    let path = Path::new(input);
    let parent = path
        .parent()
        .filter(|p| !p.as_os_str().is_empty())
        .ok_or("fixture path must be below the OS temporary directory")?;
    let temp =
        fs::canonicalize(env::temp_dir()).map_err(|e| format!("OS temporary directory: {e}"))?;
    // Use the canonical parent for policy, and pass the original for the store's
    // reparse/symlink and path-component protections.
    let canonical = fs::canonicalize(parent).map_err(|e| format!("fixture parent: {e}"))?;
    if !canonical.starts_with(&temp) || canonical.ancestors().any(|path| path.join(".git").exists())
    {
        return Err(
            "synthetic fixture must be below the OS temporary directory outside Git checkouts"
                .to_owned(),
        );
    }
    Ok(path.to_path_buf())
}

fn fixture_command(store: &FixtureStore, command: &[&str]) -> Result<Value, String> {
    match command {
        ["preview", revision, changes @ ..] => {
            let request = request(revision, changes)?;
            let affected = std::cell::RefCell::new(Vec::new());
            let preview = store.preview(&request, |prior, candidate, request| {
                *affected.borrow_mut() = fixture::validate_with_impact(prior, candidate, request)?;
                Ok(())
            })?;
            Ok(envelope(
                revision,
                true,
                Value::object([
                    (
                        "affectedRecords",
                        Value::list(affected.into_inner().into_iter().map(Value::text)),
                    ),
                    ("previewSha256", Value::text(preview.digest)),
                    ("changes", Value::text(preview.text)),
                    (
                        "requiredOwnerReceiptBytes",
                        Value::text(preview.authorization_text),
                    ),
                ]),
            ))
        }
        ["apply", revision, approval, changes @ ..] => {
            let request = request(revision, changes)?;
            let result = store.apply(&request, approval, fixture::validate)?;
            Ok(envelope(
                &result.revision,
                true,
                Value::object([("alreadyApplied", Value::Bool(result.already_applied))]),
            ))
        }
        ["recover"] => {
            let result = store.recover()?;
            let snapshot = store.snapshot()?;
            Ok(envelope(
                &snapshot.revision,
                true,
                Value::text(format!("{result:?}")),
            ))
        }
        _ => {
            let snapshot = store.snapshot()?;
            let files = fixture::bytes(&snapshot.records);
            let catalog = Catalog::load(&snapshot.revision, &files, true)?;
            Ok(envelope(
                &snapshot.revision,
                true,
                query(&catalog, &BTreeMap::new(), command)?,
            ))
        }
    }
}

fn request(revision: &str, changes: &[&str]) -> Result<Request, String> {
    let (changes, incomplete) = changes.as_chunks::<4>();
    if changes.is_empty() || !incomplete.is_empty() {
        return Err(
            "each change requires operation, store path, expected digest or none, and input file"
                .to_owned(),
        );
    }
    let mut parsed = Vec::new();
    for [operation, path, digest, input] in changes {
        let operation = match *operation {
            "create" => Operation::Create,
            "edit" => Operation::Edit,
            "transition" => Operation::Transition,
            _ => return Err("operation must be create, edit, or transition".to_owned()),
        };
        let markdown =
            fs::read_to_string(input).map_err(|error| format!("input {input}: {error}"))?;
        parsed.push(Change {
            path: (*path).to_owned(),
            operation,
            expected_digest: (*digest != "none").then(|| (*digest).to_owned()),
            markdown,
        });
    }
    Ok(Request {
        expected_revision: revision.to_owned(),
        changes: parsed,
    })
}
