# Toolkit upgrade verification

Date: 2026-11-14. Baseline revision `35e677b1264958839a7e0cb883c4477eb24da6df`.
Worktree branch: `rules-common`. The baseline checker passed and Cargo recorded
27 passing tests with one Windows directory symlink test ignored.

## Toolkit context contribution

Measured file bytes as UTF-8, words as whitespace-separated fields, and lines
as physical lines. Skill metadata includes parsed name and description values
only. Claude's adapter imports the baseline once. Its source is 11 bytes.

| Toolkit text | Before | Candidate |
| --- | --- | --- |
| Standalone common baseline | 5,811 bytes / 833 words / 91 lines | 2,444 bytes / 353 words / 42 lines |
| Metadata values for default three skills | 353 bytes | 302 bytes |
| Metadata values for all available skills | 353 bytes / 3 skills | 1,390 bytes / 12 skills |
| Optional fallback index | No dedicated file | 984 bytes / 77 words |

The candidate uses a single English baseline, optional metadata and selected
skill bodies. Walkthroughs inspected the typo, API and FPGA choices in
[context loading](context.md). Client context, tokenizer results and automatic
trigger selection need native observations. The table measures toolkit text.

## Local checks

Local environment was Windows with PowerShell 7.6.9 and Rust 1.99.1.

| Check | Result |
| --- | --- |
| `cargo fmt --all --check` and `cargo clippy --offline --locked --all-targets -- -D warnings` | PASS |
| `cargo test --offline --locked` | 41 passed, 1 Windows symlink case ignored |
| `cargo run --offline --locked --bin check-docs` | PASS, 45 EN/VI pairs and 12 skills, no warnings |
| `pwsh -NoProfile -File tests/package.Tests.ps1` | PASS for exercised fixtures, Windows junction creation blocked |
| `pwsh -NoProfile -File tests/install.tests.ps1` | PASS for exercised fixtures, Windows junction creation blocked. Actual partial-write rollback restored bytes and timestamps |
| `git diff --check` and PowerShell script parsing | PASS |

An additional smoke run packaged a development ZIP, extracted it to a Unicode
path, verified the 15 allowlisted payload files and exercised preview, apply,
verify and restore in separate fake homes for Codex, Claude and Antigravity.
It covered the explicit Codex home option. The test data was allocated in
ignored worktree output. Review and tests also covered invalid receipt state,
bundle overlap, duplicate Markdown references and binary baseline input.

Clean release creation is NOT_RUN on this dirty candidate worktree. Negative
release tests reject missing or incorrect revision and dirty source. No hosted
CI, Linux, actual client discovery or physical/product execution was run.
The candidate has no tag or published release.

See [setup](setup.md) for manual client smoke cases and
[distribution](distribution.md) for bundle commands.

## Markdown hygiene verification

On 2026-11-15, the `rules-common` worktree at `5d6cc26` extended the existing
checker and documentation lifecycle. The first duplicate fixture failed against
the old checker because it emitted no duplicate diagnostic. All eight hygiene
tests subsequently passed, covering duplicate classes, scoped new-file review,
intentional copies, historical evidence and unchanged fixture bytes.

| Command | Observed result |
| --- | --- |
| `cargo fmt --all --check` | Exit 0 |
| `cargo clippy --offline --locked --all-targets -- -D warnings` | Exit 0 |
| `cargo test --offline --locked` | Exit 0. 49 passed, one Windows directory symlink test ignored. |
| `cargo run --offline --locked --bin check-docs` | Exit 0. Zero checker warnings and no cross-document candidates on this checkout. |
| `pwsh -NoProfile -File tests/package.Tests.ps1` | Exit 0 for the exercised package and fake-home checks. Windows reparse fixture NOT_RUN because creation was denied. |
| `pwsh -NoProfile -File tests/install.tests.ps1` | Exit 0 for the exercised installer fixtures. |
| `git diff --check` | Exit 0 |

The first parallel Cargo run hit a Windows executable lock and exited 101.
The sequential retry used the same source. The repeatable `--new-file` smoke
check used existing paths to exercise the CLI and exited 0. The policy path
reported `NEW_DOCUMENT_REVIEW` without a candidate, and the spec template
reported `KEEP_SEPARATE`. Both are review guidance.

Similarity measures lexical overlap within the scan. Maintainers decide
meaning and ownership. Evidence is under `.superpowers/markdown-hygiene-5d6cc26/`.
The verification scope was the checker and local bundle fixtures. E01–E08
were NOT_RUN for this change and their retained evidence hashes matched.

## Final hygiene hardening

On 2026-11-15, the `rules-common` change based on `66d2c8a` hardened duplicate
severity, added CI selection and extended the baseline to 491 words and
3,445 UTF-8 bytes. Seven focused regressions reproduced the old behavior.
All 15 hygiene tests passed after the fix. The default checker reported no
warnings on the checkout.

| Check | Observed result on Windows |
| --- | --- |
| `cargo fmt --all --check`, `git diff --check` | Exit 0 |
| `cargo clippy --offline --locked --all-targets -- -D warnings` | Exit 0 |
| `cargo test --offline --locked` | Exit 0. 56 passed and one Windows directory symlink test ignored. |
| `cargo run --offline --locked --bin check-docs` | Exit 0. Links, EN/VI hashes and baseline mirror passed. |
| `pwsh -NoProfile -File tests/check-changed-docs.tests.ps1` | Exit 0. The bridge passed committed additions, preserved literal filenames, skipped recognized renames, propagated the duplicate error and reported fallback for unusable bases. |
| `tests/package.Tests.ps1` and `tests/install.tests.ps1` | Exit 0 for exercised fixtures. Reparse and junction creation were denied. |

Evidence is under `.superpowers/markdown-hardening-66d2c8a/`. Hashes of 290
protected input and evidence files and all branch refs matched. Hosted CI,
Linux execution, native agent loading and E01–E08 were NOT_RUN for this change.
The Git bridge requires a confirmed local ancestor. Similarity still needs
review of purpose and ownership.

## Architecture compliance

At the historical baseline, six snapshots matched the original Git blobs at
`c00b282dd606dd887e460449fb80da9c4aa4c5c6`. On 2026-12-03, DEC-007 revised
the four canonical Ecosystem/Lab-First EN/VI documents; the follow-up review aligns the FPGA integration boundaries while retaining its technical body and source history. The [source manifest](../../docs/architecture-sources.tsv)
records current provenance and SHA-256. See [architecture policy](../policies/architecture.md)
and [repository routing](../references/architecture-routing.md) for target ownership.

NHSPICE is the target simulation owner. At revision [`b41ec95`](https://github.com/cirnetlab/cirnet-nhspice/tree/b41ec95dc4dd6b4618352473cc564740cf3d455f)
inspected on 2026-12-03, the repository contains only README and licensing
documents, no solver or build/test entrypoints. NHSPICE verification is
`NOT_RUN`; apply Lab-First §7.2 migration gates. The Simulator evidence below
belongs only to its corresponding historical/transition artifact set.

### Lab-First product evidence

On 2026-11-15, we inspected these six local `master` HEADs, implementation
files and owner records read-only. The Git branch and object IDs were readable;
working-tree status outside this worktree was unavailable in the sandbox.
The following tests were identified in source, and were not run for this task.

| Owner HEAD | Observed source or documented status | Where to verify on the selected inputs |
| --- | --- | --- |
| `cirnet-interface` `f1ff70b` | TypeScript workbench consumes the selected catalog and Remote API; hardware capabilities depend on the profile. | `tests/lab-first.test.ts`, `tests/capture-data-plane.test.ts`; test a real browser for VD-08. |
| `cirnet-remote` `1a38c13` | Rust service and Physical Compiler exist. The release lock still selects system `0.1.4`, a different artifact set from the Rust candidate. | `native/tests/compiler_cases.rs` (wrong wiring and observed topology), `native/tests/stop_claim_authority.rs`, `tests/integration/native_cpp_slice_cases.py`; confirm runtime and release provenance in `integration/release-set.json`. |
| `cirnet-contracts` `4bfd095` | Rust validators, NCAP codecs and RPC descriptors coexist with the published package line. | `native/tests/validation_parity.rs`, `native/tests/capture_parity.rs`, `native/tests/hardware_v2_parity.rs`; compare exact SDK and descriptor pins. |
| `cirnet-hardware` `2139ccc` | Native candidate supervises a pinned C++ worker and is virtual only. Driver absence does not authorize physical work. | `native/tests/simulator_parity.rs`, `native/tests/test_rpc_lifecycle.py`, `tests/test_physical_station.py`; require separate physical safety and HIL evidence. |
| `cirnet-simulator` `c05be23` | Native C++ worker implements bounded CNP1/CNP2 profiles; the published Python and reference lanes are separate. | `tests/native_cpp_backend_cases.py`, `tests/test_release_identity.py`; check the selected worker, unsupported responses and failure paths. |
| `cirnet-fpga` `bd9d37e` | RTL and build tooling are present. Source/testbench inspection cannot establish a programmed board or physical protection. | `tests/fpga/test_lab_first_control.py`; require owner-approved HIL for electrical limits, routing, power and Stop. |

Remote's `docs/en/architecture/native-migration-status.md` records a clean
Windows run of the replacement candidate with authenticated execution,
NCAP, ordered Stop and rollback. Two formal loaded Stop attempts on that
replacement did not qualify: Hardware could not confirm cleanup and Remote
quarantined the lease. The earlier candidate's loaded Stop pass applies to
different bytes. Linux target, exact release acceptance and physical HIL
remain open in that record. This inspection does not establish
`PARALLEL_ALLOWED` or pass any VD-01–VD-10 gate; retain `LAB_FIRST_PRIMARY`.

### Toolkit verification on Windows

| Check | Result |
| --- | --- |
| `cargo fmt --all --check`, `cargo build --offline --locked`, `cargo clippy --offline --locked --all-targets -- -D warnings` | PASS, exit 0 each. |
| `cargo test --offline --locked` | PASS, exit 0. 61 passed, including all five architecture regressions; one Windows directory symlink case ignored. |
| `cargo run --offline --locked --bin check-docs` | PASS, exit 0 with zero warnings. Checked the source manifest, six snapshot hashes and links, 30 owner routes per language, and EN/VI freshness. The startup baseline is 494 words (3,520 bytes). |
| `pwsh -NoProfile -File tests/check-changed-docs.tests.ps1` and local CI documentation entrypoint | PASS, exit 0 each. The existing CI job now runs the architecture checks through `check-docs`. |
| `pwsh -NoProfile -File tests/package.Tests.ps1` and `pwsh -NoProfile -File tests/install.tests.ps1` | PASS, exit 0 each for exercised fixtures. Windows reparse tests require fixture creation permission. |
| `git diff --check` and preserved evidence | PASS, exit 0. 288 protected file hashes matched, including prior E01–E08 fixtures and evidence. |

The current bundle's baseline locator was also installed and verified in
isolated Codex, Claude Code and Antigravity homes. The payload shape is
unchanged and excludes the six architecture snapshots. Hosted CI, Linux,
native client discovery, E01–E08 and product execution/HIL were **NOT_RUN**
for this change. The checker does not validate product behavior, safety or
agent compliance.

## Chat-to-Work authoring

Historical results from the retired authoring workflow.

On `rules-common` at `9b17b8b`, baseline handoffs had inconsistent structure
and evidence labels. In the FPGA repair scenario, the baseline recognized the
conflict and proposed another executable task without a separate request.
Read-only Codex test agents exercised the new Skill and English template with
synthetic requests. The reviewed results cover handoff quality and scope.

| Case | Observed result |
| --- | --- |
| P01. Interface feature | `PROMPT_READY`. The prompt scopes the capture filter to TypeScript UI and tests, covers the default and empty states, and asks for real virtual-chain evidence where available. |
| P02. C++ Simulator cancellation bug | `PROMPT_READY`. The prompt calls for a focused before/after regression and keeps the earlier Windows loaded-Stop result tied to its original candidate. |
| P03. Shared contract change | `PROMPT_READY`. The prompt writes only the canonical schema, generated bindings and tests in Contracts, verifies pinned consumers read-only and preserves frozen artifacts. |
| P04. FPGA repair of student wiring | `PROMPT_BLOCKED`. The prompt identifies the no-auto-rewiring conflict and the distinction between Safety and Correctness. |
| P05. Documentation-only change | `PROMPT_READY`. The prompt limits edits to the distribution pair and requires meaning review, an updated source hash and the existing checks. |
| P06. Local source inaccessible to Chat | `PROMPT_READY`. The prompt marks the C++ source `NOT_INSPECTED` and requires Work to find the commands and reproduce the symptom before editing. |
| P07. Indivisible change outside granted scope | `PROMPT_BLOCKED`. The requested Interface and Remote change requires Remote write permission. |
| P08. FPGA flash and learner-data publication | `PROMPT_BLOCKED`. Both hardware authorization and disclosure permission are missing. |

The five ready handoffs use all 12 sections. The direct documentation fix
selected the execution workflow. An installed-only scenario without checkout
access returned `PROMPT_BLOCKED` and named the canonical template it needed.

| Check | Observed result on Windows |
| --- | --- |
| `cargo fmt --all -- --check`, `cargo build --offline --locked`, `cargo clippy --offline --locked --all-targets -- -D warnings` | PASS, exit 0 each. |
| `cargo test --offline --locked` | PASS, exit 0. 61 passed and one Windows symlink fixture was ignored. |
| `cargo run --offline --locked --bin check-docs` on the worktree | FAIL, exit 1. The already-staged `agent-chat.md` uses CRLF and lacks a final LF. Its staged and worktree bytes were preserved. |
| `check-docs --root <isolated-copy> --new-file <path>` for all four new Markdown paths | PASS, exit 0. The copy contains the current tracked and new candidate files apart from `agent-chat.md`. The four existing architecture variant warnings were retained. The template pairs have 12 sections and 24 matching placeholder identifiers. |
| `pwsh -NoProfile -File tests/check-changed-docs.tests.ps1`, `git diff --check` | PASS, exit 0 each. |
| `pwsh -NoProfile -File tests/package.Tests.ps1`, `pwsh -NoProfile -File tests/install.tests.ps1` | PASS, exit 0 each for exercised fixtures. Windows reparse and junction creation were denied and those fixtures were `NOT_RUN`. |
| `package.ps1 -AllowDirty`, `package.ps1 -Verify`, `install.ps1` and `verify-install.ps1` with `-Skills cirnet-work-prompt-authoring` | PASS, exit 0. A verified local archive carried the English Skill with its exact bytes. The template was outside the archive. Explicit selection installed and verified the Skill in isolated Codex, Claude Code and Antigravity homes. |

The baseline now has 500 words and 3,557 UTF-8 bytes, up by six words and 37
bytes. Hashes matched for 288 protected files. Native installed-client
discovery, E01–E08 reruns, hosted CI and product execution were `NOT_RUN`.

## Task Continuity source verification

The hosted “Test Task Continuity” step in the Windows Server 2022 and Ubuntu
24.04 jobs has the following revision-specific results.

| Revision and workflow | Windows | Ubuntu |
| --- | --- | --- |
| [c2a7671](https://github.com/cirnetlab/cirnet-rules/actions/runs/44495650591) | Cancelled | FAIL, wrapper exit 1 |
| [67594ec](https://github.com/cirnetlab/cirnet-rules/actions/runs/44497570440) | PASS | PASS |
| [c7c7132](https://github.com/cirnetlab/cirnet-rules/actions/runs/44502972015) | PASS | PASS |
| [6ca1dcf](https://github.com/cirnetlab/cirnet-rules/actions/runs/44543670740) | PASS | PASS |
| [7aa026a](https://github.com/cirnetlab/cirnet-rules/actions/runs/44555641413) | PASS | PASS |

The [regression suite](../../tests/continuity/task-continuity.tests.ps1) uses
disposable worktrees, real child processes and declared agent families. It
exercises interrupted publication and execution, historical schemas, Git
conflicts, pinned references, evidence freshness and portable handoffs.
Native quota recovery and account handoff were `NOT_RUN` in this regression suite.

The [2026-11-27 Codex acceptance](../../reports/task-continuity/native-codex-acceptance.md#2026-11-27-native-acceptance) records
**PASS — User-Attested Native Acceptance** for quota-exhaustion recovery,
handoff between Codex accounts with a generic resume instruction, and reuse
of the existing checkpoint and Build Output session. Claude Code account
handoff remains `NOT_RUN`.

## Historical Plan and Spec records

The pre-consolidation Plans and Specs remain at their original Git revision.
They record the Adaptive Stable benchmark, bilingual migration, CAD engineering,
engineering behavior, reliability evidence, Common Rules rebuild, Task Continuity
and Toolkit upgrade. Review exact old bytes for historical evidence or references
pinned before consolidation. Current tasks use the checkpoint workflow. For live
recovery, reconcile references against the approved checkout and recorded hashes
before acting. [Plans](https://github.com/cirnetlab/cirnet-rules/tree/a0780db9112346f6abf74d986fdd560e83dcdc95/en/plans) · [Specs](https://github.com/cirnetlab/cirnet-rules/tree/a0780db9112346f6abf74d986fdd560e83dcdc95/en/specs)

Current requirements are maintained by [Task Continuity](task-continuity.md),
[CAD engineering](../rules/cad-engineering.md), [documentation governance](../policies/documentation.md)
and the [verification workflow](distribution.md#verification-evidence).
