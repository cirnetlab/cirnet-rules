use cirnet_task_engine_poc::fixture;
use cirnet_task_engine_poc::planning::{content_sha256, fixture_approval, Catalog};
use cirnet_task_engine_poc::transaction::{Change, Operation, Request};
use std::collections::BTreeMap;

const REVISION: &str = "fixture";
const FIRST: &str = "tasks/fix-prerequisite.md";
const SECOND: &str = "tasks/fix-dependent.md";
const MILESTONE: &str = "planning/milestones/FIX-MILESTONE.md";
const SOURCE: &str = "planning/repositories/FIX-RULES.md";

fn catalog(files: &BTreeMap<String, Vec<u8>>) -> Catalog<'_> {
    Catalog::load(REVISION, files, true).unwrap()
}

fn reseal_approvals(records: &mut BTreeMap<String, String>) {
    records.retain(|path, _| !path.ends_with(".approval"));
    let files = fixture::bytes(records);
    let reviewed = catalog(&files);
    for record in reviewed
        .records
        .values()
        .filter(|record| !record.scope_digest.is_empty())
    {
        records.insert(
            format!("receipts/{}.approval", record.id),
            fixture_approval(&record.id, &record.digest, &record.scope_digest),
        );
    }
}

fn modify(records: &mut BTreeMap<String, String>, path: &str, from: &str, to: &str) {
    assert!(records[path].contains(from));
    records.insert(path.into(), records[path].replace(from, to));
}

#[test]
fn validates_complete_graph_before_query_and_deployment() {
    for (from, to, error) in [
        ("depends=none", "depends=FIX-MISSING", "MissingDependency"),
        ("depends=none", "depends=FIX-PREREQUISITE", "SelfDependency"),
        ("depends=none", "depends=FIX-DEPENDENT", "Cycle"),
        (
            "depends=none",
            "depends=FIX-DEPENDENT,FIX-DEPENDENT",
            "duplicate",
        ),
        (
            "scope=FIX-RULES:src",
            "scope=FIX-RULES:src/../outside",
            "scope",
        ),
        ("priority=10", "priority=010", "priority"),
    ] {
        let mut records = fixture::initial_records();
        modify(&mut records, FIRST, from, to);
        records.retain(|path, _| !path.ends_with(".approval"));
        let files = fixture::bytes(&records);
        let result = Catalog::load(REVISION, &files, true)
            .err()
            .expect("invalid graph");
        assert!(result.contains(error), "{result}");
    }
}

#[test]
fn orders_by_milestone_then_priority_then_stable_id() {
    let mut records = fixture::initial_records();
    modify(
        &mut records,
        SECOND,
        "depends=FIX-PREREQUISITE",
        "depends=none",
    );
    reseal_approvals(&mut records);
    assert_eq!(
        catalog(&fixture::bytes(&records)).next(),
        Some("FIX-DEPENDENT")
    );

    modify(&mut records, FIRST, "priority=10", "priority=5");
    reseal_approvals(&mut records);
    assert_eq!(
        catalog(&fixture::bytes(&records)).next(),
        Some("FIX-PREREQUISITE")
    );

    records.insert(
        "planning/milestones/FIX-EARLY.md".into(),
        records[MILESTONE]
            .replace("FIX-MILESTONE", "FIX-EARLY")
            .replace("order=1", "order=0"),
    );
    records.insert(
        "planning/specs/FIX-EARLY-SPEC.md".into(),
        records["planning/specs/FIX-SPEC.md"]
            .replace("FIX-SPEC", "FIX-EARLY-SPEC")
            .replace("FIX-MILESTONE", "FIX-EARLY"),
    );
    records.insert(
        "planning/plans/FIX-EARLY-PLAN.md".into(),
        records["planning/plans/FIX-PLAN.md"]
            .replace("FIX-PLAN", "FIX-EARLY-PLAN")
            .replace("FIX-SPEC", "FIX-EARLY-SPEC"),
    );
    modify(&mut records, SECOND, "plan=FIX-PLAN", "plan=FIX-EARLY-PLAN");
    reseal_approvals(&mut records);
    assert_eq!(
        catalog(&fixture::bytes(&records)).next(),
        Some("FIX-DEPENDENT")
    );

    modify(
        &mut records,
        "planning/milestones/FIX-EARLY.md",
        "depends=none",
        "depends=FIX-MILESTONE",
    );
    modify(&mut records, FIRST, "depends=none", "depends=FIX-DEPENDENT");
    records.retain(|path, _| !path.ends_with(".approval"));
    let files = fixture::bytes(&records);
    let error = Catalog::load(REVISION, &files, true)
        .err()
        .expect("combined gate must fail");
    assert!(
        error.contains("combined planning graph") && error.contains("Cycle"),
        "{error}"
    );
}

#[test]
fn binding_edits_invalidate_scope_and_candidate_gate_is_rechecked() {
    let prior = fixture::initial_records();
    let mut candidate = prior.clone();
    modify(&mut candidate, SOURCE, &"1".repeat(40), &"3".repeat(40));
    let files = fixture::bytes(&candidate);
    let error = Catalog::load(REVISION, &files, true)
        .err()
        .expect("old owner receipts fail");
    assert!(error.contains("receipt does not match"), "{error}");

    candidate = prior.clone();
    candidate.insert(
        "planning/milestones/FIX-GATE.md".into(),
        prior[MILESTONE]
            .replace("FIX-MILESTONE", "FIX-GATE")
            .replace("order=1", "order=0"),
    );
    modify(
        &mut candidate,
        MILESTONE,
        "depends=none",
        "depends=FIX-GATE",
    );
    modify(
        &mut candidate,
        FIRST,
        "- Status: APPROVED",
        "- Status: IN_PROGRESS",
    );
    reseal_approvals(&mut candidate);
    let mut changes = Vec::new();
    for (path, markdown) in &candidate {
        let original = prior.get(path);
        if original == Some(markdown) {
            continue;
        }
        let operation = if path == FIRST {
            Operation::Transition
        } else if original.is_some() {
            Operation::Edit
        } else {
            Operation::Create
        };
        changes.push(Change {
            path: path.clone(),
            operation,
            markdown: markdown.clone(),
            expected_digest: original.map(|text| content_sha256(text.as_bytes())),
        });
    }
    let request = Request {
        expected_revision: REVISION.into(),
        changes,
    };
    let error = fixture::validate(&prior, &candidate, &request).unwrap_err();
    assert!(
        error.contains("candidate execution prerequisites"),
        "{error}"
    );
}

#[test]
fn a_cancelled_prerequisite_needs_an_explicit_accepted_replacement() {
    let mut records = fixture::initial_records();
    modify(
        &mut records,
        FIRST,
        "- Status: APPROVED",
        "- Status: CANCELLED",
    );
    let replacement = records[FIRST]
        .replace("FIX-PREREQUISITE", "FIX-REPLACEMENT")
        .replace("replaces=none", "replaces=FIX-PREREQUISITE")
        .replace("- Status: CANCELLED", "- Status: COMPLETED");
    records.insert("tasks/fix-replacement.md".into(), replacement.clone());
    reseal_approvals(&mut records);
    assert_eq!(catalog(&fixture::bytes(&records)).next(), None);

    let evidence = b"Synthetic replacement accepted.\n";
    let files = fixture::bytes(&records);
    let scope = &catalog(&files).records["FIX-REPLACEMENT"]
        .scope_digest
        .clone();
    let receipt = format!(
        "cirnet-fixture-acceptance-v1\nid=FIX-REPLACEMENT\nsha256={}\nscope-sha256={scope}\nevidence-sha256={}\n",
        content_sha256(replacement.as_bytes()), content_sha256(evidence)
    );
    records.insert(
        "evidence/FIX-REPLACEMENT.txt".into(),
        String::from_utf8(evidence.to_vec()).unwrap(),
    );
    records.insert("receipts/FIX-REPLACEMENT.acceptance".into(), receipt);
    assert_eq!(
        catalog(&fixture::bytes(&records)).next(),
        Some("FIX-DEPENDENT")
    );
}
