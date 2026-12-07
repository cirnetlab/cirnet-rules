# Development management foundation

The [staged Context store](../../management/context/project-state.md) is a local-first projection of the committed Context baseline. It is available for review and read-only use. Existing Chat and agent clients retain their configured Context source. DEC-001, DEC-003 and DEC-008 retain authority until the owner explicitly changes them. [Source authority](https://github.com/cirnetlab/cirnet-context/blob/bbe97ecb7cd8ffd0bc24dd3128b3b34bebb862bf/AGENTS.md)

| Boundary | Owner and storage |
| --- | --- |
| Planning and specifications | [State](../../management/context/project-state.md), [Roadmap](../../management/context/roadmap.md) and approved task records own the plan, scope, dependencies and acceptance criteria. Existing technical specs keep their respective owners. |
| Tasks, decisions and issues | `management/context/tasks/`, `decisions/` and `known-issues/` hold the editable records for future adoption. Identifiers stay stable. Completed tasks and resolved or superseded records live in the sealed archive. |
| Agent execution and progress | [Task Continuity](task-continuity.md) owns execution checkpoints, resume and handoff. Progress, owner approval, acceptance and publication are distinct events. |
| Quality gates, evidence and adapters | The current verification, benchmark, controlled-process, packaging and installation engines retain their entrypoints and evidence ownership. A future adapter calls those entrypoints. |
| Historical material | [Changelog](../../management/context/archive/changelog.md), calendar indexes, original evidence links and preserved records are readable. The [migration manifest](../../management/context/migration-manifest.json) binds each imported file to its source and records the byte-verified recovery bundle. [Context license](../../management/context/LICENSE) |

Git-backed Markdown owns planning and task data. The native Rust core reads it locally and provides the same query results to human and JSON consumers.

## Read and validate with Python

Run from the Rules checkout using Python 3.10 or later and its standard library.

```powershell
python -I -B management/records.py get NV-004
python -I -B management/records.py get DEC-008
python -I -B management/records.py history 2026-12-07
python -I -B management/records.py validate
python -I -B management/records.py validate --verify-import
```

Lookup resolves exactly one record per ID. Validation checks lifecycle placement, local links and sealed archive digests. The import option also compares initial operational file digests. These checks run on the local tree. The original Context CLI verifies its own committed snapshot.

## Task Engine boundary

The [native Task Engine](../../management/task-engine-poc/Cargo.toml) extends the Phase 2 crate at its existing path. It reads raw Git objects for `management/context/` from an exact, locally available 40-character hexadecimal commit ID in the selected Rules worktree. It checks the migration manifest, Context license and sealed archive inventory and content before validating records and returning results. The reader uses local Git objects and disables remote transports. [Upstream provenance and notices](../../management/task-engine-poc/PROVENANCE.md)

| Boundary | Contract |
| --- | --- |
| Planning and compatibility | The core models Project → Roadmap → Milestone → Specification → Plan → Task, with explicit repository and dependency references. Each stable CIRNET ID has one Markdown record. Imported tasks, decisions and issues retain their recorded lifecycle and provenance. Missing planning, repository, writable scope and dependency mappings are reported as unresolved. |
| Execution and acceptance | Task Continuity owns execution progress. Scope approval, evidence submission and owner acceptance are distinct. Imported completion without verified acceptance evidence remains `completion-unverified` and cannot satisfy a dependency. A cancelled prerequisite requires an explicit approved replacement that has verified acceptance. |
| Readiness | The core validates the whole corpus before filtering. Invalid metadata, duplicate IDs, invalid references, self-dependencies and cycles are errors. Eligibility requires verified scope approvals and accepted prerequisites, including milestone gates. `next` chooses the lowest milestone order, then the lowest numeric priority, then the lexicographically first task ID. |
| Milestones and ongoing work | Milestone summaries report accepted and in-review task counts. In-progress records surface as `continuity` and direct agents to the existing checkpoint. In-review records stay outside new work selection. |

### Native CLI

Run from the Rules checkout with a supported Rust toolchain and an external Cargo target directory. These commands use the Phase 2 baseline commit to inspect the staged import.

```powershell
$env:CARGO_TARGET_DIR = Join-Path ([IO.Path]::GetTempPath()) 'cirnet-task-target'
$engine = 'management/task-engine-poc/Cargo.toml'
$source = @('--json', '--repo', (Get-Location).Path, '--rev', 'a0ba3a4d7ad0f8928ce0f7d34953fad27f1c1f98')
cargo run --offline --locked --manifest-path $engine -- @source validate
cargo run --offline --locked --manifest-path $engine -- @source explain NV-005
cargo run --offline --locked --manifest-path $engine -- @source context NV-005
cargo run --offline --locked --manifest-path $engine -- @source next
```

Place `--json` first for deterministic `schemaVersion: 1` output with `revision`, `authority` and `result`. Omit it for human-readable output. Exit code `0` indicates success, including a `null` result from `next` when no task is eligible. Exit code `2` reports an error on stderr.

For a structured repository record, put `--bind ID PATH` after `--rev FULL_COMMIT` and before the query to check a local binding. The path must be a Git worktree root with the recorded HTTPS origin and exact HEAD revision. The check uses local Git metadata and leaves approval and unresolved imported mappings under the existing Context authority.

| Command | Result |
| --- | --- |
| `project`, `bindings`, `roadmap`, `milestones`, `specs`, `plans`, `plan ID` | Inspect planning records, source references and repository bindings. |
| `tasks [--state STATE]`, `task ID`, `record ID`, `ready`, `blocked`, `in-review` | List or inspect current and historical work. The state filter also accepts `continuity`, `accepted`, `cancelled` and `completion-unverified`. |
| `explain ID`, `next`, `context ID`, `validate` | See dependencies and blockers, select work, retrieve execution references or validate the store. |

Inspect `plan ID`, select with `next`, and retrieve `context ID`. Each reference gives a revision, a store-relative path, a SHA-256 and any relevant section names. Use `git show "<revision>:management/context/<source.path>"` for a committed record or open `generations/<revision>/files/<source.path>` within the fixture. Verify the record digest and read the named sections for full requirements, constraints, exclusions, technical references, acceptance criteria and applicable Rules and Skills. Check the repository bindings, writable scope, approvals, evidence, stop conditions and any Task Continuity checkpoint before starting authorized work. The committed import has unresolved mappings and reports no eligible task. Its `staged-read-only` results direct agents to the existing Context authority.

### Synthetic fixture transactions

Create a fixture at a new `fixture-<lowercase-name>` path below the OS temporary directory, outside Git checkouts. Its bundled plan has two synthetic repository bindings. `FIX-DEPENDENT` becomes eligible after the accepted completion of `FIX-PREREQUISITE`.

```powershell
$fixture = Join-Path ([IO.Path]::GetTempPath()) ('fixture-' + [guid]::NewGuid().ToString('N'))
cargo run --offline --locked --manifest-path $engine -- --json fixture-init $fixture
cargo run --offline --locked --manifest-path $engine -- --json --fixture $fixture plan FIX-PLAN
cargo run --offline --locked --manifest-path $engine -- --json --fixture $fixture next
cargo run --offline --locked --manifest-path $engine -- --json --fixture $fixture context FIX-PREREQUISITE
```

| Syntax after `--fixture PATH` | Result |
| --- | --- |
| `preview REV (OP PATH EXPECTED_SHA256_OR_NONE INPUT_FILE)+` | Validate and show the exact record changes, old and new digests, affected record references and required receipt bytes. |
| `apply REV APPROVAL_ID (OP PATH EXPECTED_SHA256_OR_NONE INPUT_FILE)+` | Revalidate the same request and publish it using the matching owner receipt. |
| `recover` | Resolve a pending publication or report a conflict. |

Use `create`, `edit` or `transition` for `OP`. Use the current fixture revision, relative store paths, exact expected record digests (`none` for creation) and UTF-8 input files. After approving the exact preview, the fixture owner installs `requiredOwnerReceiptBytes` out of band at `owner-approvals/<approval-id>.txt`, preserving its LF bytes. The receipt binds the fixture identity and preview digest. The approval ID only locates that receipt.

Fixture scope approval and acceptance use separate records under `receipts/`. Scope approval binds exact record bytes and the fingerprint of the applicable plan, specification, milestone, roadmap, project and repository records. Acceptance binds task bytes, the approved scope and previously submitted evidence. The accepted scope is immutable. These controls rely on a trusted local fixture owner and cooperating processes. They provide no independent reviewer authentication or protection against malicious programs using the same OS account.

Transactions use a bounded OS lock, revalidate requests under the lock and record the operation, affected paths, prior and new digests, and approval reference. The engine publishes a sealed generation by atomically switching `CURRENT` on the local fixture filesystem. `recover` checks `PENDING`, finishes a valid authorized publication, or discards the pending intent if its receipt was removed before publication. Conflicting or corrupt state requires review. These guarantees cover cooperating readers and writers and supported local filesystem operations. Power-loss durability and publication into Git-backed Context are outside this fixture boundary.

## Roadmap

1. Clean Foundation & Context Archive.
2. Planning & Task Management.
3. Agent Execution & Progress Tracking.
4. Testing, Benchmark & Evidence.
5. Qt Dashboard.
6. Pilot & Final Migration.

The [historical Qt shell](https://github.com/cirnetlab/cirnet-rules/tree/52c163e638578bc8f8afe03b3d7bf7e2c0d21b8c/desktop) remains a design reference for the dashboard phase.
