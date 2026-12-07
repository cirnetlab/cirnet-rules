# Backlog.md provenance

The Task Engine proof of concept adapts algorithms and test expectations from [Backlog.md `236629be15381f6c3694026854d6e53441b2280c`](https://github.com/MrLesk/Backlog.md/tree/236629be15381f6c3694026854d6e53441b2280c), version 1.57.4. The upstream copyright is Copyright (c) 2025 Backlog.md. Its complete MIT notice is retained in [LICENSE-BACKLOG](LICENSE-BACKLOG).

| Upstream | Adaptation in this crate |
| --- | --- |
| [`getTaskReadiness`](https://github.com/MrLesk/Backlog.md/blob/236629be15381f6c3694026854d6e53441b2280c/src/utils/readiness.ts) | `assess` derives readiness from uniquely resolved direct dependencies. CIRNET requires an explicit accepted completion and validates the entire graph before producing rows. |
| [`createTaskRecordIndex`](https://github.com/MrLesk/Backlog.md/blob/236629be15381f6c3694026854d6e53441b2280c/src/utils/task-record-index.ts) and [dependency graph traversal](https://github.com/MrLesk/Backlog.md/blob/236629be15381f6c3694026854d6e53441b2280c/src/utils/dependency-graph.ts) | The ordered Rust index includes historical identities and rejects collisions. The prototype validates acyclicity using a topological pass. |
| [Readiness cases](https://github.com/MrLesk/Backlog.md/blob/236629be15381f6c3694026854d6e53441b2280c/src/test/readiness.test.tsx), [graph cases](https://github.com/MrLesk/Backlog.md/blob/236629be15381f6c3694026854d6e53441b2280c/src/test/dependency-graph.test.ts) and [malformed dependencies](https://github.com/MrLesk/Backlog.md/blob/236629be15381f6c3694026854d6e53441b2280c/src/test/malformed-task-dependencies.test.ts) | [Rust fixtures and tests](tests/readiness.rs) adapt the cases to CIRNET IDs, accepted history and fail-closed validation. |

The Rust implementation uses the standard library. The synthetic Markdown grammar, operation statuses, explicit acceptance data and topological validation are CIRNET-specific. The test fixtures contain synthetic IDs and proof locators. See the [development management guide](../../en/docs/development-management.md#task-engine-boundary) for the production ownership boundary.
