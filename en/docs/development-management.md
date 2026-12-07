# Development management foundation

The [staged Context store](../../management/context/project-state.md) is a local-first projection of the committed Context baseline. It is available for review and read-only use. Existing Chat and agent clients retain their configured Context source. DEC-001, DEC-003 and DEC-008 retain authority until the owner explicitly changes them. [Source authority](https://github.com/cirnetlab/cirnet-context/blob/bbe97ecb7cd8ffd0bc24dd3128b3b34bebb862bf/AGENTS.md)

| Boundary | Owner and storage |
| --- | --- |
| Planning and specifications | [State](../../management/context/project-state.md), [Roadmap](../../management/context/roadmap.md) and approved task records own the plan, scope, dependencies and acceptance criteria. Existing technical specs keep their respective owners. |
| Tasks, decisions and issues | `management/context/tasks/`, `decisions/` and `known-issues/` hold the editable records for future adoption. Identifiers stay stable. Completed tasks and resolved or superseded records live in the sealed archive. |
| Agent execution and progress | [Task Continuity](task-continuity.md) owns execution checkpoints, resume and handoff. Progress, owner approval, acceptance and publication are distinct events. |
| Quality gates, evidence and adapters | The current verification, benchmark, controlled-process, packaging and installation engines retain their entrypoints and evidence ownership. A future adapter calls those entrypoints. |
| Historical material | [Changelog](../../management/context/archive/changelog.md), calendar indexes, original evidence links and preserved records are readable. The [migration manifest](../../management/context/migration-manifest.json) binds each imported file to its source and records the byte-verified recovery bundle. [Context license](../../management/context/LICENSE) |

Git-backed files own canonical planning and task data. A future Rust core can read them locally. SQLite may hold rebuildable indexes or operational state. The future Qt shell may reuse navigation, the main window, theme, settings presentation and generic widgets from the [historical UI reference](https://github.com/cirnetlab/cirnet-rules/tree/52c163e638578bc8f8afe03b3d7bf7e2c0d21b8c/desktop).

## Read and validate

Run from the Rules checkout using Python 3.10 or later and its standard library.

```powershell
python -I -B management/records.py get NV-004
python -I -B management/records.py get DEC-008
python -I -B management/records.py history 2026-12-07
python -I -B management/records.py validate
python -I -B management/records.py validate --verify-import
```

Lookup resolves exactly one record per ID. Validation checks lifecycle placement, local links and sealed archive digests. The import option also compares initial operational file digests. These checks run on the local tree. The original Context CLI verifies its own committed snapshot.

## Roadmap

1. Clean Foundation & Context Archive.
2. Planning & Task Management.
3. Agent Execution & Progress Tracking.
4. Testing, Benchmark & Evidence.
5. Qt Dashboard.
6. Pilot & Final Migration.
