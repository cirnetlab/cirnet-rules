use crate::planning::{fixture_approval, Catalog, Kind};
use crate::transaction::{Operation, Request};
use std::collections::BTreeMap;

pub fn bytes(records: &BTreeMap<String, String>) -> BTreeMap<String, Vec<u8>> {
    records
        .iter()
        .map(|(path, text)| (path.clone(), text.as_bytes().to_vec()))
        .collect()
}

pub fn validate(
    prior: &BTreeMap<String, String>,
    candidate: &BTreeMap<String, String>,
    request: &Request,
) -> Result<(), String> {
    validate_with_impact(prior, candidate, request).map(|_| ())
}

pub fn validate_with_impact(
    prior: &BTreeMap<String, String>,
    candidate: &BTreeMap<String, String>,
    request: &Request,
) -> Result<Vec<String>, String> {
    let previous_files = bytes(prior);
    let current_files = bytes(candidate);
    let previous = Catalog::load(&request.expected_revision, &previous_files, true)?;
    let current = Catalog::load("preview", &current_files, true)?;
    for id in previous
        .tasks
        .keys()
        .filter(|id| previous.tasks[*id].accepted)
    {
        if !current.tasks.get(id).is_some_and(|task| task.accepted)
            || previous.records[id].scope_digest != current.records[id].scope_digest
        {
            return Err(format!("{id} has immutable accepted scope and evidence"));
        }
    }
    for change in &request.changes {
        let after = current.records.values().find(|r| r.path == change.path);
        let before = previous.records.values().find(|r| r.path == change.path);
        match (change.operation, before, after) {
            (Operation::Create, None, Some(record)) => {
                if record.kind == Kind::Task && record.status != "APPROVED" {
                    return Err(format!(
                        "{} must be created in APPROVED lifecycle",
                        record.id
                    ));
                }
            }
            (Operation::Edit, Some(before), Some(after)) if before.status == after.status => {
                if matches!(before.status, "COMPLETED" | "CANCELLED") {
                    return Err(format!("{} has an immutable terminal lifecycle", before.id));
                }
            }
            (Operation::Transition, Some(before), Some(after)) if after.kind == Kind::Task => {
                let allowed = matches!(
                    (before.status, after.status),
                    ("APPROVED", "IN_PROGRESS" | "BLOCKED" | "CANCELLED")
                        | ("IN_PROGRESS", "IN_REVIEW" | "BLOCKED" | "CANCELLED")
                        | ("BLOCKED", "APPROVED" | "CANCELLED")
                        | ("IN_REVIEW", "IN_PROGRESS" | "COMPLETED" | "CANCELLED")
                );
                if !allowed
                    || before.fields != after.fields
                    || before.title != after.title
                    || !same_task_content(
                        prior,
                        candidate,
                        &change.path,
                        before.status,
                        after.status,
                    )
                {
                    return Err(format!(
                        "{} has an invalid transition or changes approved scope",
                        after.id
                    ));
                }
                if matches!(after.status, "IN_PROGRESS" | "COMPLETED")
                    && !current.tasks[&after.id].prerequisites_met
                {
                    return Err(format!(
                        "{} does not meet candidate execution prerequisites",
                        after.id
                    ));
                }
                if after.status == "IN_PROGRESS"
                    && before.status == "APPROVED"
                    && previous.tasks[&before.id].state != "ready"
                {
                    return Err(format!(
                        "{} is not ready to begin from the prior revision",
                        before.id
                    ));
                }
                if after.status == "COMPLETED" {
                    let evidence = format!("evidence/{}.txt", after.id);
                    if after.acceptance.is_none()
                        || !prior.contains_key(&evidence)
                        || prior.get(&evidence) != candidate.get(&evidence)
                    {
                        return Err(format!(
                            "{} requires existing unchanged evidence and owner acceptance",
                            after.id
                        ));
                    }
                }
            }
            (Operation::Create, None, None) | (Operation::Edit, None, None)
                if change.path.starts_with("evidence/") || change.path.starts_with("receipts/") =>
            {
                if let Some(name) = change.path.strip_prefix("evidence/") {
                    let id = name.strip_suffix(".txt").unwrap_or("");
                    if current.records.get(id).is_none_or(|r| r.kind != Kind::Task)
                        || previous
                            .records
                            .get(id)
                            .is_some_and(|r| r.status == "COMPLETED")
                    {
                        return Err(format!("{} cannot be mutated for this task", change.path));
                    }
                }
            }
            _ => {
                return Err(format!(
                    "invalid operation or lifecycle for {}",
                    change.path
                ))
            }
        }
    }
    let mut affected = std::collections::BTreeSet::new();
    for (id, after) in &current.records {
        let changes_record = previous.records.get(id).is_none_or(|before| {
            before.digest != after.digest
                || before.scope_digest != after.scope_digest
                || before.approval != after.approval
                || before.acceptance != after.acceptance
        });
        let changes_state = previous.tasks.get(id) != current.tasks.get(id);
        let changes_attachment = request
            .changes
            .iter()
            .any(|change| change.path == format!("evidence/{id}.txt"));
        if changes_record || changes_state || changes_attachment {
            affected.insert(id.clone());
            if let Some(milestone) = current
                .tasks
                .get(id)
                .and_then(|view| view.milestone.as_ref())
            {
                affected.insert(milestone.clone());
            }
        }
    }
    Ok(affected.into_iter().collect())
}

fn same_task_content(
    prior: &BTreeMap<String, String>,
    candidate: &BTreeMap<String, String>,
    path: &str,
    before: &str,
    after: &str,
) -> bool {
    // Metadata parsing already verified that the canonical Status field is unique.
    let new_status = format!("- Status: {after}");
    let old_status = format!("- Status: {before}");
    let mut changed = false;
    let mut in_metadata = false;
    let rewritten = prior[path]
        .split_inclusive('\n')
        .map(|line| {
            if line.starts_with("## ") {
                in_metadata = matches!(line.trim_end(), "## Metadata" | "## 1. Metadata");
            }
            if in_metadata && !changed && line.trim_end() == old_status {
                changed = true;
                line.replacen(&old_status, &new_status, 1)
            } else {
                line.to_owned()
            }
        })
        .collect::<String>();
    changed && rewritten == candidate[path]
}

fn item(id: &str, title: &str, fields: &str, content: &str) -> String {
    format!("# {id} — {title}\n\n<!-- cirnet-planning-v1\n{fields}\n-->\n\n{content}\n")
}

fn task(id: &str, repository: &str, depends: &str) -> String {
    item(id, "Verify a synthetic integration contract",
        &format!("plan=FIX-PLAN\nrepositories={repository}\npriority=10\ndepends={depends}\nscope={repository}:src\nreplaces=none"),
        &format!(
            "## 1. Metadata\n\n- Task ID: {id}\n- Status: APPROVED\n\n\
            ## 2. Objective\n\nVerify this repository's side of the fixture interface.\n\n\
            ## 3. Requirements\n\nKeep the synthetic interface stable.\n\n\
            ## 5. Approved decisions\n\nUse the fixture plan and specification.\n\n\
            ## 6. Scope & constraints\n\nOnly synthetic source under the bound repository's src directory.\n\n\
            ## 7. Acceptance criteria\n\nThe synthetic interface test passes and has an explicit fixture acceptance receipt.\n\n\
            ## Rules and Skills\n\nRead the plan and specification and use Task Continuity before execution.\n\n\
            ## Stop conditions\n\nStop on missing fixture authorization or a contract mismatch."
        ))
}

pub fn initial_records() -> BTreeMap<String, String> {
    execution_records(None).expect("bundled fixture is valid")
}

pub fn execution_records(bases: Option<[&str; 2]>) -> Result<BTreeMap<String, String>, String> {
    if bases.is_some_and(|values| {
        values.iter().any(|value| {
            value.len() != 40
                || value.bytes().all(|byte| byte == b'0')
                || !value
                    .bytes()
                    .all(|byte| byte.is_ascii_digit() || (b'a'..=b'f').contains(&byte))
        })
    }) {
        return Err(
            "a full nonzero lower-case SHA-1 is required for each fixture worktree".to_owned(),
        );
    }
    let mut records = BTreeMap::from([
        ("planning/projects/FIX-PROJECT.md".to_owned(),
            item("FIX-PROJECT", "Synthetic CIRNET integration", "repositories=FIX-RULES,FIX-CONSUMER",
                "## Objective\n\nCheck planning and dependency behavior across two synthetic repositories.")),
        ("planning/roadmaps/FIX-ROADMAP.md".to_owned(),
            item("FIX-ROADMAP", "Prepare the fixture", "project=FIX-PROJECT",
                "## Objective\n\nProve prerequisite acceptance before dependent execution.")),
        ("planning/milestones/FIX-MILESTONE.md".to_owned(),
            item("FIX-MILESTONE", "Synthetic integration", "roadmap=FIX-ROADMAP\norder=1\ndepends=none",
                "## Objective\n\nVerify the fixture contract.\n\n## Acceptance criteria\n\nBoth fixture tasks have explicit acceptance.")),
        ("planning/specs/FIX-SPEC.md".to_owned(),
            item("FIX-SPEC", "Fixture acceptance contract", "milestone=FIX-MILESTONE",
                "## Requirements\n\nThe consumer needs a verified prerequisite.\n\n## Constraints\n\nUse synthetic fixtures.\n\n## Exclusions\n\nNo real repository writes.\n\n## Technical references\n\nUse the synthetic protocol specification in the plan.")),
        ("planning/plans/FIX-PLAN.md".to_owned(),
            item("FIX-PLAN", "Fixture integration plan", "spec=FIX-SPEC\nrepositories=FIX-RULES,FIX-CONSUMER",
                "## Steps\n\n1. Verify the rules contract.\n2. Accept the prerequisite.\n3. Verify the consumer contract.\n\n## Scope\n\nBoth fixture bindings.\n\n## Verification\n\nRun the fixture contract test and submit its evidence.")),
        ("tasks/fix-prerequisite.md".to_owned(), task("FIX-PREREQUISITE", "FIX-RULES", "none")),
        ("tasks/fix-dependent.md".to_owned(), task("FIX-DEPENDENT", "FIX-CONSUMER", "FIX-PREREQUISITE")),
    ]);
    for (index, (id, side, digit)) in [
        ("FIX-RULES", "rules", "1"),
        ("FIX-CONSUMER", "consumer", "2"),
    ]
    .into_iter()
    .enumerate()
    {
        let (origin, revision) = match bases {
            Some(values) => (
                format!("https://fixture.invalid/{side}"),
                values[index].to_owned(),
            ),
            None => (format!("fixture:{side}"), digit.repeat(40)),
        };
        records.insert(format!("planning/repositories/{id}.md"),
            item(id, "Synthetic repository binding",
                &format!("project=FIX-PROJECT\norigin={origin}\nrevision={revision}\nbinding=synthetic/{side}"), ""));
    }

    let initial = bytes(&records);
    let catalog = Catalog::load("initial", &initial, true).expect("bundled fixture is valid");
    for id in ["FIX-SPEC", "FIX-PLAN", "FIX-PREREQUISITE", "FIX-DEPENDENT"] {
        let record = &catalog.records[id];
        records.insert(
            format!("receipts/{id}.approval"),
            fixture_approval(id, &record.digest, &record.scope_digest),
        );
    }
    Ok(records)
}
