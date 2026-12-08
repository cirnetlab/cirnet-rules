use cirnet_task_engine_poc::fixture;
use cirnet_task_engine_poc::planning::{content_sha256, fixture_approval, Catalog};
use cirnet_task_engine_poc::transaction::{Change, FixtureStore, Operation, Request};
use std::{
    fs,
    path::{Path, PathBuf},
    process::{Command, Output},
    time::{SystemTime, UNIX_EPOCH},
};

const IMPORT: &str = "a0ba3a4d7ad0f8928ce0f7d34953fad27f1c1f98";
const TASK: &str = "tasks/fix-prerequisite.md";

fn cli() -> Command {
    let mut command = Command::new(env!("CARGO_BIN_EXE_cirnet-task"));
    command.arg("--json");
    command
}

fn successful(output: Output) -> String {
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    String::from_utf8(output.stdout).unwrap()
}

fn committed(args: &[&str]) -> String {
    let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
    successful(
        cli()
            .arg("--repo")
            .arg(repo)
            .args(["--rev", IMPORT])
            .args(args)
            .output()
            .unwrap(),
    )
}

#[test]
fn phase_two_import_has_stable_records_and_no_implicitly_approved_work() {
    let validated = committed(&["validate"]);
    assert!(validated.contains("\"recordCount\":27"));
    let live = committed(&["task", "NV-005"]);
    assert!(live.contains("\"status\":\"APPROVED\""));
    assert!(live.contains("unresolved"));
    let historical = committed(&["task", "NV-010"]);
    assert!(historical.contains("\"archived\":true"));
    assert!(historical.contains("\"accepted\":false"));
    assert!(committed(&["record", "DEC-008"]).contains("Explicit Context persistence gate"));
    assert!(committed(&["record", "ISSUE-001"]).contains("Remote inventory differs"));
    assert!(committed(&["next"]).contains("\"result\":null"));
    assert_eq!(committed(&["tasks"]), committed(&["tasks"]));
}

struct Temporary(PathBuf);

impl Temporary {
    fn new(label: &str) -> Self {
        let unique = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let path =
            std::env::temp_dir().join(format!("cirnet-{label}-{}-{unique}", std::process::id()));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
}

impl Drop for Temporary {
    fn drop(&mut self) {
        if let Err(error) = fs::remove_dir_all(&self.0) {
            eprintln!("could not remove synthetic test directory: {error}");
        }
    }
}

fn fixture_command(root: &Path, args: &[&str]) -> String {
    successful(
        cli()
            .arg("--fixture")
            .arg(root)
            .args(args)
            .output()
            .unwrap(),
    )
}

fn change(path: &str, operation: Operation, expected: Option<&str>, markdown: String) -> Change {
    Change {
        path: path.into(),
        operation,
        expected_digest: expected.map(str::to_owned),
        markdown,
    }
}

fn apply(root: &Path, input: &Path, store: &FixtureStore, approval: &str, request: &Request) {
    let preview = store.preview(request, fixture::validate).unwrap();
    let mut encoded = Vec::new();
    for (index, change) in request.changes.iter().enumerate() {
        let path = input.join(format!("change-{index}.txt"));
        fs::write(&path, &change.markdown).unwrap();
        let operation = match change.operation {
            Operation::Create => "create",
            Operation::Edit => "edit",
            Operation::Transition => "transition",
        };
        encoded.extend([
            operation.into(),
            change.path.clone(),
            change
                .expected_digest
                .clone()
                .unwrap_or_else(|| "none".to_owned()),
            path.to_str().unwrap().to_owned(),
        ]);
    }
    let args: Vec<&str> = encoded.iter().map(String::as_str).collect();
    let mut preview_args = vec!["preview", &request.expected_revision];
    preview_args.extend(&args);
    assert!(fixture_command(root, &preview_args).contains(&preview.digest));
    let result = cli()
        .arg("--fixture")
        .arg(root)
        .args(["apply", &request.expected_revision, approval])
        .args(&args)
        .output()
        .unwrap();
    assert!(!result.status.success());
    assert!(String::from_utf8_lossy(&result.stderr).contains("approval receipt is missing"));
    // This test explicitly acts as the synthetic local fixture owner.
    fs::write(
        root.join("owner-approvals").join(format!("{approval}.txt")),
        preview.authorization_text,
    )
    .unwrap();
    let mut apply_args = vec!["apply", &request.expected_revision, approval];
    apply_args.extend(args);
    assert!(fixture_command(root, &apply_args).contains("\"alreadyApplied\":false"));
    assert!(fixture_command(root, &apply_args).contains("\"alreadyApplied\":true"));
}

fn next_status(store: &FixtureStore, status: &str, mut extras: Vec<Change>) -> Request {
    let snapshot = store.snapshot().unwrap();
    let files = fixture::bytes(&snapshot.records);
    let catalog = Catalog::load(&snapshot.revision, &files, true).unwrap();
    let task = &catalog.records["FIX-PREREQUISITE"];
    let updated = snapshot.records[TASK].replace(
        &format!("- Status: {}", task.status),
        &format!("- Status: {status}"),
    );
    let approval = "receipts/FIX-PREREQUISITE.approval";
    let mut changes = vec![
        change(
            TASK,
            Operation::Transition,
            Some(&task.digest),
            updated.clone(),
        ),
        change(
            approval,
            Operation::Edit,
            Some(&content_sha256(snapshot.records[approval].as_bytes())),
            fixture_approval(
                "FIX-PREREQUISITE",
                &content_sha256(updated.as_bytes()),
                &task.scope_digest,
            ),
        ),
    ];
    changes.append(&mut extras);
    Request {
        expected_revision: snapshot.revision,
        changes,
    }
}

#[test]
fn fixture_plan_to_owner_accepted_prerequisite_unlocks_other_repository() {
    let parent = Temporary::new("native-planning");
    let root = parent.0.join("fixture-native");
    successful(cli().arg("fixture-init").arg(&root).output().unwrap());
    let store = FixtureStore::open(&root).unwrap();
    assert!(fixture_command(&root, &["plan", "FIX-PLAN"]).contains("FIX-CONSUMER"));
    assert!(fixture_command(&root, &["next"]).contains("\"id\":\"FIX-PREREQUISITE\""));
    assert!(fixture_command(&root, &["explain", "FIX-DEPENDENT"])
        .contains("lacks verified accepted completion"));
    let context = fixture_command(&root, &["context", "FIX-PREREQUISITE"]);
    for value in [
        "FIX-RULES:src",
        "Acceptance criteria",
        "Approved decisions",
        "Stop conditions",
        "Rules and Skills",
        "Technical references",
        "scopeApproval",
        "Task Continuity",
    ] {
        assert!(context.contains(value), "missing {value}: {context}");
    }

    let invalid = next_status(&store, "COMPLETED", Vec::new());
    assert!(store
        .preview(&invalid, fixture::validate)
        .unwrap_err()
        .contains("invalid transition"));
    let start = next_status(&store, "IN_PROGRESS", Vec::new());
    apply(&root, &parent.0, &store, "start", &start);
    assert!(
        fixture_command(&root, &["task", "FIX-PREREQUISITE"]).contains("\"state\":\"continuity\"")
    );

    let evidence = "Synthetic contract test passed.\n";
    let review = next_status(
        &store,
        "IN_REVIEW",
        vec![change(
            "evidence/FIX-PREREQUISITE.txt",
            Operation::Create,
            None,
            evidence.into(),
        )],
    );
    apply(&root, &parent.0, &store, "submit", &review);
    assert!(fixture_command(&root, &["in-review"]).contains("FIX-PREREQUISITE"));
    assert!(fixture_command(&root, &["next"]).contains("\"result\":null"));
    assert!(store
        .preview(
            &next_status(&store, "COMPLETED", Vec::new()),
            fixture::validate
        )
        .unwrap_err()
        .contains("owner acceptance"));

    let mut complete = next_status(&store, "COMPLETED", Vec::new());
    let before_acceptance = store.snapshot().unwrap();
    let before_files = fixture::bytes(&before_acceptance.records);
    let before_catalog = Catalog::load(&before_acceptance.revision, &before_files, true).unwrap();
    let scope = &before_catalog.records["FIX-PREREQUISITE"].scope_digest;
    let task_digest = content_sha256(complete.changes[0].markdown.as_bytes());
    let receipt = format!("cirnet-fixture-acceptance-v1\nid=FIX-PREREQUISITE\nsha256={task_digest}\nscope-sha256={scope}\nevidence-sha256={}\n", content_sha256(evidence.as_bytes()));
    complete.changes.push(change(
        "receipts/FIX-PREREQUISITE.acceptance",
        Operation::Create,
        None,
        receipt,
    ));
    apply(&root, &parent.0, &store, "accept", &complete);
    assert!(fixture_command(&root, &["task", "FIX-PREREQUISITE"]).contains("\"accepted\":true"));
    assert!(fixture_command(&root, &["next"]).contains("\"id\":\"FIX-DEPENDENT\""));
    assert!(fixture_command(&root, &["milestones"]).contains("\"acceptedCount\":1"));
}

#[test]
fn committed_repository_binding_checks_local_origin_head_and_root() {
    let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
    let git = |args: &[&str]| {
        successful(
            Command::new("git")
                .current_dir(&repo)
                .args(args)
                .output()
                .unwrap(),
        )
        .trim()
        .to_owned()
    };
    let revision = git(&["rev-parse", "HEAD"]);
    let origin = git(&["config", "--local", "--get", "remote.origin.url"]);
    let verify = cirnet_task_engine_poc::snapshot::verify_binding;
    assert!(Path::new(&verify(&repo, &origin, &revision).unwrap()).is_absolute());
    assert!(verify(&repo, &origin, &"0".repeat(40)).is_err());
    assert!(verify(&repo, "https://example.invalid/unrelated", &revision).is_err());
    assert!(verify(&repo.join("management"), &origin, &revision).is_err());
}

#[test]
fn execution_fixture_exposes_pinned_bindings_and_scope_in_one_snapshot() {
    let tmp = Temporary::new("phase4-native-contract");
    let root = tmp.0.join("fixture-execution");
    let first = "a".repeat(40);
    let second = "b".repeat(40);
    successful(
        cli()
            .arg("fixture-init")
            .arg(&root)
            .args(["--execution-bases", &first, &second])
            .output()
            .unwrap(),
    );
    let result = fixture_command(&root, &["execution"]);
    assert!(result.contains("\"selected\":{"));
    assert!(result.contains("\"id\":\"FIX-PREREQUISITE\""));
    assert!(result.contains(&format!("\"revision\":\"{first}\"")));
    assert!(result.contains("\"origin\":\"https://fixture.invalid/rules\""));
    let context = fixture_command(&root, &["context", "FIX-DEPENDENT"]);
    assert!(context.contains(&format!("\"revision\":\"{second}\"")));
    assert!(context.contains("\"scopeSha256\":\""));
}

#[test]
fn quality_native_contract_keeps_applicability_separate_from_original_verdict() {
    let tools = successful(cli().args(["quality", "tools"]).output().unwrap());
    assert!(tools.contains("\"schemaVersion\":1"));
    assert!(tools.contains("\"id\":\"rustsec\""));
    assert!(tools.contains("\"integration\":\"reference-only\""));
    let observed = successful(
        cli()
            .args([
                "quality",
                "aggregate",
                "unit:PASS:applicable:machine-observation",
                "analysis:PASS:stale:machine-observation",
            ])
            .output()
            .unwrap(),
    );
    assert!(observed.contains("\"technicalVerdict\":\"BLOCKED\""));
    assert!(observed.contains("\"outstanding\":[\"analysis\"]"));
    assert!(observed.contains("\"ownerAccepted\":false"));
    let failed = cli()
        .args([
            "quality",
            "aggregate",
            "unit:PASS:applicable:claimed",
            "unit:PASS:applicable:claimed",
        ])
        .output()
        .unwrap();
    assert_eq!(failed.status.code(), Some(2));
}
