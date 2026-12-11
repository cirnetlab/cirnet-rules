# Development management

## Owner and coding agent workflow

1. Discuss the roadmap, milestone and plan with AI Chat. In **Roadmap &
   Plans**, the owner saves the approved scope, requirements and acceptance
   criteria. Use another task only when it helps split the work.
2. Open the coding agent directly on the authorized worktree and provide the
   approved management checkout and plan ID. The agent retrieves the plan and
   applicable references, checks scope and continuity, then implements and
   verifies the agreed work.
3. The agent records implementation changes, results, evidence and blockers
   against the selected plan revision. Reopen the Dashboard or refresh
   **Progress & Changelog** to review the dated entries.
4. The owner reviews results and records acceptance through the applicable
   approval process. Use **Testing** and **Benchmark** for independent checks.

For example, tell the coding agent “Implement approved plan plan-1 from this
management checkout in the approved worktree. Read the current plan and
checkpoint, then record actual changes and verification results.”

The shared CLI `scripts/development-plan.ps1` reads and writes
`management/development-plans.json` in the selected Git worktree. List the
records and load an approved plan with the Dashboard closed.

```powershell
./scripts/development-plan.ps1 -Action List -Repository $management
'{"id":"plan-1"}' |
    pwsh -NoProfile -NonInteractive -File scripts/development-plan.ps1 -Action Context -Repository $management
```

The owner uses `Save` to create or revise roadmap, milestone and plan
records. Use the current `result.basis`, the intended record and
`-ConfirmOwner` or `confirmOwner: true` for a write. Record actual
changes through `RecordProgress` using the selected plan ID, basis and
progress entry. Structured JSON can also be passed through `-RequestFile`.
Reload on a conflict and review the affected work before reapplying a change.
A material amendment keeps earlier revisions and observations while
reassessing applicability. Use [Task Continuity](distribution.md#task-continuity)
for checkpoints and interrupted work. Plan approval identifies scope. Changes
to requirements, independent acceptance and publication each require authorization.

For rehearsal, pass `-Isolated` with a disposable Git worktree that has a
local commit and no origin. The Dashboard launch option `--isolated-authoring`
enables that same scope. Keep imported Context records staged and follow the
[governance gates](#phase-7-pilot-and-governance-gates).

## Independent testing and benchmark

Open **Testing** or **Benchmark**, select a local worktree and exact commit,
and preview a supported check. Review the executable, inputs and prerequisites,
then authorize the run. Open the result for diagnostics and evidence. Run
history, comparison and export use the same engine as the CLI.

Use an absolute path to a reviewed native `rustc` executable obtained with
`rustup which rustc` when using Rustup. This example previews and runs a
software test after the owner approves the preview.

```powershell
$target = @('-Repository', $checkout, '-Revision', $commit, '-Engine', $rustc)
./scripts/run-verification.ps1 -Action Discover -Repository $checkout -Revision $commit -Engine $rustc
$preview = '{"checkId":"rust-test"}' |
    pwsh -NoProfile -NonInteractive -File scripts/run-verification.ps1 -Action Preview @target |
    ConvertFrom-Json
# Review the preview before supplying authorization.
$run = @{
    checkId = 'rust-test'
    fingerprint = $preview.result.fingerprint
    authorized = $true
    runId = [guid]::NewGuid().ToString('N')
}
$run | ConvertTo-Json -Compress |
    pwsh -NoProfile -NonInteractive -File scripts/run-verification.ps1 -Action Run @target
```

Choose `rust-benchmark` for the software benchmark. It records one warm-up
and five measured runs. `History` lists runs. `Status`, `Cancel` and
`Export` take a `runId`. `Compare` takes the candidate `runId` and
`baselineRunId` and checks whether measurements are compatible. Use the
existing [quality CLI](#unified-quality-management) for the broader adapter
catalog, change impact, evidence reuse and fixture integrations. Optional
[Agent benchmarking](behavioral-evaluation.md) uses its own authorization.

## Staged Context and retained engineering interfaces

The [staged Context store](../../management/context/project-state.md) is a local-first projection of the committed Context baseline. It is available for review and read-only use. Existing Chat and agent clients retain their configured Context source. DEC-001, DEC-003 and DEC-008 retain authority until the owner explicitly changes them. [Source authority](https://github.com/cirnetlab/cirnet-context/blob/bbe97ecb7cd8ffd0bc24dd3128b3b34bebb862bf/AGENTS.md)

| Boundary | Owner and storage |
| --- | --- |
| Planning and specifications | [State](../../management/context/project-state.md), [Roadmap](../../management/context/roadmap.md) and approved task records own the plan, scope, dependencies and acceptance criteria. Existing technical specs keep their respective owners. |
| Tasks, decisions and issues | `management/context/tasks/`, `decisions/` and `known-issues/` hold the editable records for future adoption. Identifiers stay stable. Completed tasks and resolved or superseded records live in the sealed archive. |
| Agent execution and progress | [Task Continuity](task-continuity.md) owns execution checkpoints, resume and handoff. Progress, owner approval, acceptance and publication are distinct events. |
| Quality gates, evidence and adapters | The current verification, benchmark, controlled-process, packaging and installation engines retain their entrypoints and evidence ownership. The independent workflow uses the supported local entrypoints. |
| Historical material | [Changelog](../../management/context/archive/changelog.md), calendar indexes, original evidence links and preserved records are readable. The [migration manifest](../../management/context/migration-manifest.json) binds each imported file to its source and records the byte-verified recovery bundle. [Context license](../../management/context/LICENSE) |

Git-backed Markdown owns planning and task data. The native Rust core reads it locally and provides the same query results to human and JSON consumers.

## Read and validate with Python

Run from the CIRNET Testing checkout using Python 3.10 or later and its standard library.

```powershell
python -I -B management/records.py get NV-004
python -I -B management/records.py get DEC-008
python -I -B management/records.py history 2026-12-07
python -I -B management/records.py validate
python -I -B management/records.py validate --verify-import
```

Lookup resolves exactly one record per ID. Validation checks lifecycle placement, local links and sealed archive digests. The import option also compares initial operational file digests. These checks run on the local tree. The original Context CLI verifies its own committed snapshot.

## Task Engine boundary

The [native Task Engine](../../management/task-engine-poc/Cargo.toml) extends the Phase 2 crate at its existing path. It reads raw Git objects for `management/context/` from an exact, locally available 40-character hexadecimal commit ID in the selected CIRNET Testing worktree. It checks the migration manifest, Context license and sealed archive inventory and content before validating records and returning results. The reader uses local Git objects and disables remote transports. [Upstream provenance and notices](../../management/task-engine-poc/PROVENANCE.md)

| Boundary | Contract |
| --- | --- |
| Planning and compatibility | The core models Project → Roadmap → Milestone → Specification → Plan → Task, with explicit repository and dependency references. Each stable CIRNET ID has one Markdown record. Imported tasks, decisions and issues retain their recorded lifecycle and provenance. Missing planning, repository, writable scope and dependency mappings are reported as unresolved. |
| Execution and acceptance | Task Continuity owns execution progress. Scope approval, evidence submission and owner acceptance are distinct. Imported completion without verified acceptance evidence remains `completion-unverified` and cannot satisfy a dependency. A cancelled prerequisite requires an explicit approved replacement that has verified acceptance. |
| Readiness | The core validates the whole corpus before filtering. Invalid metadata, duplicate IDs, invalid references, self-dependencies and cycles are errors. Eligibility requires verified scope approvals and accepted prerequisites, including milestone gates. `next` chooses the lowest milestone order, then the lowest numeric priority, then the lexicographically first task ID. |
| Milestones and ongoing work | Milestone summaries report accepted and in-review task counts. In-progress records surface as `continuity` and direct agents to the existing checkpoint. In-review records stay outside new work selection. |

### Native CLI

Run from the CIRNET Testing checkout with a supported Rust toolchain and an external Cargo target directory. These commands use the Phase 2 baseline commit to inspect the staged import.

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

## Controlled Agent execution

This retained interface supports isolated fixtures and separately authorized Agent evaluation.

The [execution coordinator](../../scripts/task-execution.ps1) consumes the existing native selection and execution context. `Providers` probes native CLI identity and capabilities only. `Handoff` returns read-only context at an exact committed revision. Codex and Claude Code use same-family Task Continuity handoff when exact provider containment is unavailable. The coordinator assumes trusted local binaries and never establishes approval by observing a CLI flag or a process exit.

| Action | Result |
| --- | --- |
| `Providers` | Report native availability, version and observed flags. |
| `Handoff` | Retrieve pinned context for an authorized same-family handoff. Use `-Repository` and `-Revision`, with optional `-TaskId`. |
| Fixture `Prepare` | Select eligible work or the existing unfinished checkpoint and describe the exact execution receipt. |
| Fixture `Step` | Execute one bounded synthetic implementation or verification step. The same Task Continuity task is reused after a pause. |
| Fixture `Reconcile -ConfirmStopped` | Reconcile the same checkpoint after an interrupted edit when the owner confirms it stopped and the exact scoped result is already present. |
| Fixture `Progress` | Reconstruct task, plan and milestone projections from current machine observations, checkpoint state and separate acceptance records. |

Fixture actions take a trusted `-Engine` executable, the isolated `-Fixture`, a `-BindingsFile`, and the `-AgentFamily`. Create the fixture with `fixture-init PATH --execution-bases RULES_COMMIT CONSUMER_COMMIT` and use the exact HEADs of two disposable repositories beside it in the OS temporary directory. The v1 bindings JSON contains `schemaVersion: 1` and a `worktrees` object mapping `FIX-RULES` and `FIX-CONSUMER` to absolute paths. Local origins are `https://fixture.invalid/rules` and `https://fixture.invalid/consumer`. The runnable workflow test supplies the fixture and illustrates the receipt and recovery contracts.

```powershell
./scripts/task-execution.ps1 -Action Providers -AgentFamily codex
./scripts/task-execution.ps1 -Action Progress -Engine $binary -Fixture $fixture -BindingsFile $bindings
./tests/execution/workflow.tests.ps1 -Engine $binary
```

JSON uses schema version 1. Add `-Human` for a readable view. The owner installs the exact receipt returned by `Prepare` out of band. `Step` checks the receipt, digest-bound context, clean or reconciled worktree and checkpoint before dispatch. Implementation and verification each have one attempt. A lost or interrupted observation requires reconciliation. `-Cancel` stops before dispatch, and interrupting a controlled process uses the existing process cleanup. Both worktrees and the fixture are coordinated with bounded local locks.

Observed implementation leads to `verification-pending`. A later `Step` verifies without repeating the edit and then stops at `awaiting-review`. Separate Phase 3 owner transactions submit evidence and accept the prerequisite. The next invocation can then select its dependent. Technical verification and accepted task counts stay distinct. This automation writes only the designated files in the disposable fixture. [Task Continuity and handoff](distribution.md#task-continuity) · [Fixture trace](../../tests/execution/workflow.tests.ps1)

## Unified quality management

[Quality CLI](../../scripts/task-quality.ps1) produces schema version 1 JSON. It reads the native adapter catalog and uses the existing Git inspection, Task Continuity, provider and benchmark boundaries. Add `-Human` for an interactive summary. Output record IDs, criterion IDs and Git paths remain case sensitive. Checks are ordered by ID, and Git change rows retain their source layer and rename endpoints. Optional evidence, measurements or scopes use `null` when unavailable. A rejected request exits with code `2` and a `BLOCKED` diagnostic. A successful read can contain individual `FAIL`, `NOT_RUN` or `BLOCKED` observations.

| Action | Result |
| --- | --- |
| `Tools` | Native catalog, detected versions, prerequisites and preview-only commands. |
| `Plan` | Scoped changes, components, required and unaffected obligations, and unresolved impact. Use exact `-Baseline` and `-Candidate` commits. Add `-IncludeWorktree` only for the selected candidate HEAD. |
| `Normalize` | Parse a selected `-Tool` result at `-ArtifactPath` and `-ArtifactSha256`. Retains original artifact identity and distinguishes format consistency from observed execution. |
| `Applicability` | Compare an expected and recorded basis in a pinned v1 JSON input. Returns applicability and reason. |
| `Prepare` / `Execute` | Preview or run one supported synthetic `-CheckId`. The owner supplies the exact previewed receipt separately. |
| `Report` | Required-check verdicts, original observations, applicability, review state and the selected test, software benchmark and Agent benchmark domains. |

```powershell
./scripts/task-quality.ps1 -Action Tools -Engine $binary -Repository $repo
./scripts/task-quality.ps1 -Action Plan -Repository $repo -Baseline $base -Candidate $head -IncludeWorktree
./scripts/task-quality.ps1 -Action Report -Engine $binary -Repository $repo -Baseline $base -Candidate $head
./tests/quality/workflow.tests.ps1 -Engine $binary
```

An optional `-RequirementsPath` and `-RequirementsSha256` pins a v1 object with a `requiredChecks` array. Each entry has `id` and `criterionIds`. An unmapped mandatory obligation remains outstanding. The owner-discovery preview cannot grant execution or erase unresolved coverage.

`Report` accepts optional `-TaskId` and `-ManagementRevision` for exact staged task, plan and milestone references, and `-ProgressFixture` with `-ProgressBindingsFile` for the existing Phase 4 progress projection. An existing strict claim can be read using the current `report-claim` result and checkpoint pins. Use `-ClaimCheckId` to link it to a known obligation only when the candidate and sealed criterion mapping agree. `-SoftwareReportPath` with `-SoftwareReportSha256` reads owner workload metrics. `-AgentSessionPath` with `-AgentManifestSha256` reads a preview or a pinned completed session. Completed sessions also require `-AgentSummarySha256`, and independently reviewed sessions provide `-AgentEvidenceIndexSha256` and `-AgentQualityReportSha256`.

Use `applicable`, `stale`, `incompatible`, `incomplete` and `unavailable` separately from the original technical verdict. Confirmed selective reuse requires the measured check, criterion coverage, relevant inputs, tool and environment. A changed source revision can keep relevant inputs equivalent. Acceptance is a separate management record. Reports preserve the original owner evidence in place and refer to it by digest or current Task Continuity identity.

## Qt Dashboard

The Dashboard reads staged Context records from an exact source commit and refreshes planning records from the selected management worktree.
Use a trusted CIRNET Testing checkout, an existing build of cirnet-task, and
PowerShell 7.2 or later. Build with Qt 6.5+ Widgets, C++20 and CMake 3.22+.
Enable testing when the Qt Test component is available.

```powershell
cmake -S desktop -B $build "-DCMAKE_PREFIX_PATH=$qt" -DBUILD_TESTING=ON
cmake --build $build --config Release
ctest --test-dir $build -C Release --output-on-failure
./desktop/tests/read-core.tests.ps1 -Engine $binary
& $dashboard --repository $repo --revision $head --engine $binary --pwsh $pwsh
```

Use the Qt runtime that matches the build compiler. On Windows, add its bin
directory to the session PATH, then launch cirnet-dashboard.exe from the build
output. The base Qt directory, output directory, executable paths and exact
CIRNET Testing commit in the example refer to local selections.

Use `--verification-storage <path>` to select an absolute local evidence
directory outside Git worktrees for independent runs. The CLI accepts the
same directory through `-StorageRoot`.

The Dashboard opens to a summary of the pinned workspace. KPI cards, milestone
progress and task distribution reflect the committed snapshot. Quality and
benchmark panels use the selected evidence profile and show when measurements
or history are unavailable.

In Settings, browse for trusted local paths or fill blank fields with available
suggestions. Use current HEAD to fill the exact local commit, then select Apply.
Settings also saves light or dark appearance, English or Vietnamese, text size
and active-view refresh. Use Ctrl+B to collapse the sidebar, Ctrl+F to search
Tasks or documents, and F5 to refresh. Double-click a task or document to read
its pinned source. Cancel refresh to stop a request. A failed page refresh
marks the retained observation as stale.

An optional version 1 local JSON profile selected with --profile supplies:

- contextRepository, checkpointRoot and checkpointTask for local binding and
  read-only Continuity discovery and verification.
- qualityRepository, qualityBaseline and qualityCandidate for the existing
  quality plan and report. The Rules checkout and selected snapshot are
  defaults for the quality repository and candidate. Pinned Requirements and
  Claim inputs follow the quality CLI fields documented above. ClaimResultPath
  is relative to the selected quality repository. Run strict claim review from
  the original pinned verifier checkout when the checkpoint binds its path.
- SoftwareReportPath and SoftwareReportSha256, AgentSessionPath and
  AgentManifestSha256 with optional AgentSummarySha256, AgentEvidenceIndexSha256
  and AgentQualityReportSha256. Select existing evidence with its exact hashes.
  Tool, ArtifactPath and ArtifactSha256 optionally select a normalized adapter
  artifact under the current quality contract.
- fixture and fixtureBindings for the engine's isolated fixture and existing
  execution bindings. Select --fixture explicitly for each application session.

Keep profile files in approved local storage. The read-only bridge accepts a
fixed query list and returns versioned JSON with repository, revision, mode,
record and observation time. The Task Engine owns planning, dependencies,
eligibility and staged records. Task Continuity owns checkpoint status.
The execution and quality entrypoints own provider probes and evidence
interpretation. Publication, owner acceptance, applicability, verification and
execution progress remain separate source fields. The dashboard stores only
local UI preferences and connection settings.

The historical Qt shell at commit 52c163e638578bc8f8afe03b3d7bf7e2c0d21b8c
informed the sidebar, content pane and appearance controls. The implementation
and assets in desktop were independently authored for this checkout.

## Phase 7 pilot and governance gates

Phase 7 evaluated supervised Windows installation and recovery from a
reviewed operational package. The existing fixture and Task Engine preserve
that evidence and its authorization model. Task Continuity retains the
original task identities and seals. Technical results and owner acceptance
are distinct records.

The current GitHub repository is [CIRNET Testing](https://github.com/cirnetlab/cirnet-testing)
(ID `1449897513`). Its former repository URL identifies the same repository.
Use the name and path of the verified local checkout. Checkpoint and artifact
discovery accepts either origin and uses the original namespace. Historical
records keep their original repository IDs and references.

Review the reversible migration sequence before taking any identity-changing
step. Keep Context authoritative through preparation and rehearsal. Preserve
DEC-001, DEC-003 and DEC-008 pending explicit owner decisions. Check both
the local destination and the GitHub repository identity before approval.
Verify checkpoint seals, Task Keys, repository bindings and artifact paths
before moving storage or worktrees. Approve governance activation,
publication, rename, relocation and Context retirement independently.
Use an isolated rehearsal and maintain one writable canonical record store
during any authorized cutover.

## Roadmap

Historical toolkit implementation phases

1. Clean Foundation & Context Archive.
2. Planning & Task Management.
3. Agent Execution & Progress Tracking.
4. Testing, Benchmark & Evidence.
5. Qt Dashboard.
6. Pilot & Final Migration.
