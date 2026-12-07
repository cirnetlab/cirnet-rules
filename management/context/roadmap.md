# CIRNETLAB — Roadmap

Last updated: 2026-12-07

## 1. Direction

CIRNET is a long-term STEM and engineering learning ecosystem with Lab-First as its foundational electronics laboratory architecture. See [ecosystem architecture](https://github.com/cirnetlab/cirnet-rules/blob/5c1e1cc2ca5924b2b54a2486d4d849f29f11638a/docs/tai-lieu-kien-tuc-he-thong/cirnetlab-architecture-en.md) and [Lab-First architecture](https://github.com/cirnetlab/cirnet-rules/blob/5c1e1cc2ca5924b2b54a2486d4d849f29f11638a/docs/tai-lieu-kien-tuc-he-thong/cirnet-architecture-lab-first-en.md). These are architecture targets, not proof of current implementation.

## 2. Current approved context work

| Priority | Outcome | Status / evidence | Dependencies |
| --- | --- | --- | --- |
| Current | Partitioned Context lifecycle and retrieval | DEC-009; migration [CI PASS](https://github.com/cirnetlab/cirnet-context/actions/runs/47134452046); calendar refinement [CI PASS](https://github.com/cirnetlab/cirnet-context/actions/runs/47138978028); new website instructions and independent fresh-chat test pending | Preserve history and DEC-008 |
| Next use | Adopt Chat A/B handoff and event-based context update | Owner reports read-only fresh-chat check passed; full cross-account handoff NOT_RUN | Authorized GitHub access and user approval of tasks |
| Follow-up | Reconcile repository map and shared account configuration | OPEN; ISSUE-001 / cross-account NOT_RUN | Actual local checkout evidence and website configuration |

## 3. Product priorities

The Lab-First architecture identifies Virtual Digital E2E as the first acceptance priority and later expansion to Virtual Analog, Physical Digital and instruments. Treat that as architecture direction, not a newly approved dated implementation schedule. Current product roadmap, selected revisions and acceptance evidence must be reconciled before scheduling or marking a milestone completed.

| Priority / milestone | Objective | Owner / dependencies | Acceptance | Status / task |
| --- | --- | --- | --- | --- |
| 1 | NHSPICE/CSEP-only internal backend transition | Hardware/NHSPICE and necessary consumers, DEC-011 | G1–G7 and owner acceptance | [NV-011](archive/tasks/nv-011.md) COMPLETED 2026-12-07, G1–G7 PASS; NV-008 remains superseded |
| 2 | Single Canonical Version | Approved NV-010 owners; coherent transition prerequisite | Applicable canonical gates, no duplicate CNP removal | [NV-010](archive/tasks/nv-010.md) COMPLETED 2026-12-07, AC-01–08 PASS; [accepted evidence](archive/changelog/2026/12/07.md) |
| 3 | Performance optimization on stable canonical CSEP baseline | After NV-010; scope separately approved | Future measured correctness-preserving qualification | Deferred, no task ID |
| 4 | Production qualification and distribution clearance | Actual target, containment, rights and owner authority | Separate production/release gates, no physical claim | Deferred / blocked as applicable, no task ID |

## 4. Deferred and unresolved planning

DEC-011 approves the ordering above, not dates or a production release. Preserve deferred NV-008 obligations: full performance/resource/fault qualification, target OS containment and actual Mini PC, new feature breadth beyond current functionality, full SBOM/license reconciliation, recovery/destructive-retirement prerequisites. No regular CNP benchmark or active legacy runtime retained for comparison. Owner reports GitHub cirnet-simulator deleted after internal acceptance; connector returned 404. Preserve historical recovery evidence and unresolved exact historic rehearsal, production/live/distribution prerequisites; do not infer they passed. No new follow-up task IDs, dates or product versions authorized.

## 5. Update convention

Record only approved planning changes with date, rationale and linked decision/task; reflect consequential changes in state and changelog. Keep independently versioned repositories and the existing safety/verification boundaries.
