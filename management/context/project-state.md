# CIRNETLAB — Project State

ChatGPT Project: CIRNETLAB
Last updated: 2026-12-07 (Asia/Ho_Chi_Minh)
Baseline: initial persistent context setup; not a fresh product source/runtime audit.

## 1. Current objectives

- Maintain shared, persistent ChatGPT context across User A and User B, and across Chat A/B generations.
- Keep the thesis and long-term CIRNET engineering-learning ecosystem aligned with applicable architecture.
- Keep product execution and evidence under owning repositories and cirnet-rules.

## 2. Active decisions

- [DEC-001](decisions/dec-001.md): GitHub context repository and Chat A/B separation.
- [DEC-002](decisions/dec-002.md): retain original Project Sources; share static copies.
- [DEC-003](decisions/dec-003.md): approved task handoff, review and event-driven update.
- [DEC-004](decisions/dec-004.md): context CLI, validation and limited event-based write authority.

- [DEC-005](decisions/dec-005.md): approved modular/package-driven ecosystem and Lab-centered workbench direction; refined by DEC-007.

- [DEC-006](decisions/dec-006.md): approved integration refinement; Studio deferred; NHSPICE transition clarified by DEC-007.

- [DEC-007](decisions/dec-007.md): approved target, package integration, AI/MCP and NHSPICE migration gates; NV-003 tracks documentation synchronization.

- [DEC-008](decisions/dec-008.md): read-only by default; explicit persistence authorization required for each eligible event; new tasks additionally require scope approval.

- [DEC-009](decisions/dec-009.md): calendar-partitioned lifecycle; current State remains date-independent; DEC-008 unchanged.

- [DEC-010](decisions/dec-010.md): CSEP/NHSPICE transition; no mandatory legacy parity; deletion separately gated.

- [DEC-011](decisions/dec-011.md): bounded internal G1–G7 transition accepted (NV-011 COMPLETED); sole CSEP, native model semantics, canonicalization before optimization; production/distribution separate.

## 3. Repository status

| Domain | Status / evidence |
| --- | --- |
| cirnet-context | DEC-009 calendar refinement implemented at bd08eb7; [CI PASS](https://github.com/cirnetlab/cirnet-context/actions/runs/47138978028), 45/45 tests. Previous partition migration: 130a5c4, 35/35 tests. Historical CLI and workflow evidence: NV-001 and NV-002. |
| Product repositories | Initialization inventory was NOT_INSPECTED. [NV-006](archive/tasks/nv-006.md) COMPLETED 2026-12-04: Database 4e5f84e, Remote 11c3f24, Interface test correction d2ed8dc; all ten approved software criteria PASS, selected Windows 121-file package and locked Linux evidence retained. See [acceptance history](archive/changelog/2026/12/04.md). No product release/physical verification implied; unrelated product state not inferred. |
| cirnet-rules | [NV-009](archive/tasks/nv-009.md) COMPLETED 2026-12-05: [72856b0](https://github.com/cirnetlab/cirnet-rules/commit/72856b0b0e1461a0bfa0b38db3414b5c896660c3), [CI PASS](https://github.com/cirnetlab/cirnet-rules/actions/runs/47476763871), six criteria PASS; 24-payload clean Windows package, EN/VI and isolated layout evidence accepted. Code commenting convention integrated; no runtime changes or release/client-loading qualification. See [acceptance history](archive/changelog/2026/12/05.md). |
| Repository map | [Historical inventory](archive/references/cirnetlab-local-repository-map.md), dated 2026-11-29; not a live checkout inspection. |

Architecture documents contain historical snapshots and targets; do not equate them with verified current capabilities. DEC-010 refines DEC-007's simulation transition; static copies remain unchanged pending separate synchronization.

[NV-011](archive/tasks/nv-011.md) COMPLETED 2026-12-07: G1–G7 PASS (independent review and owner acceptance), CSEP/NHSPICE sole selected backend, NCAP3 simulation-only writer, shared code/historical readers retained. Windows 148-file candidate manifest `379d61339ee22ee20707547508db7af238316872c1de451bf219764291ef434c`, Chromium 4/4 and Native Mount 1/1, byte-identical recovery; accepted Hardware 67dd519, later bf515cc separately [CI PASS](https://github.com/cirnetlab/cirnet-hardware/actions/runs/47687741099), Remote 6dff5d1, NHSPICE d426ff4 (documentation delta), CLI a5b95a9. Owner reports cirnet-simulator repository deleted; connector GET 404; exact historical recovery rehearsal and live deployment not established. NV-007/NV-008 remain superseded; production/rights gates open. See [closure history](archive/changelog/2026/12/07.md).

[NV-010](archive/tasks/nv-010.md) COMPLETED 2026-12-07, AC-01–08 PASS; accepted internal 148-file candidate manifest `1f5247e52152f7edffa71ee0a02429efe4b5199055f1952d41f2b2b68aedbfa8`, five project profiles 1.1-only, CG1.3, Remote canonical DB bootstrap at 0007_auth_maintenance, obsolete guest/inline-capture runtime removed, sealed historical NCAP readers retained per NV-011. [Remote a22c8c7](https://github.com/cirnetlab/cirnet-remote/commit/a22c8c7b86d124cccae8996f69b574f5d1b5cf64) and [Hardware 84eca82](https://github.com/cirnetlab/cirnet-hardware/commit/84eca8218033177090d1ee4536144982d6d8a3b2) match reviewed patch scope and blob prefixes; both push CI PASS. Five Chromium, four Debian final checks PASS, offline recovery and DB preservation verified in inventoried scope. Owner-reported closed checkpoint 630da9ff325b4b67b436bea8923ea171 integrity PASS. See [closure history](archive/changelog/2026/12/07.md). No external release or production qualification.

## 4. Active tasks

Closed tasks remain at their stable paths; consult only when relevant.

| Task ID | Objective | Status | Next action / evidence |
| --- | --- | --- | --- |
| [NV-003](tasks/nv-003.md) | Lab-centered architecture EN/VI synchronization | IN_REVIEW | Four approved files excluded from repeat review and unchanged; previous CI PASS; [Rules fc93967](https://github.com/cirnetlab/cirnet-rules/commit/fc939671ad5435c8fd4002e8d7d3eda091e0d7be) aligns FPGA and routing (ISSUE-004); [CI](https://github.com/cirnetlab/cirnet-rules/actions/runs/47108364906) in progress; product migration NOT_RUN. |

| [NV-004](tasks/nv-004.md) | CIRNET Rules reliability, recovery and efficiency hardening | IN_REVIEW | Corrective review at [56ce084](https://github.com/cirnetlab/cirnet-rules/commit/56ce08402aaa3519655c70e1df133a157b309740), [workflow PASS](https://github.com/cirnetlab/cirnet-rules/actions/runs/47235978671); three fixes implemented, 6/8 criteria scoped PASS; AC-04 controlled performance confirmation and AC-08 final acceptance pending [NV-005](tasks/nv-005.md). Prior review retained in task; latest evidence summarized in NV-005. |

## 5. Pending tasks

See [roadmap.md](roadmap.md) for direction. Approved tasks below await execution.

| Task ID | Objective | Status | Next action / evidence |
| --- | --- | --- | --- |
| [NV-005](tasks/nv-005.md) | Controlled Git performance verification and conditional optimization | APPROVED | Compare 29c78e3 vs 56ce084 under controlled conditions; attribute Linux worker/snapshot cost, optimize only if material regression confirmed; preserve safety and unaffected evidence; Work Prompt on request. |

## 6. Known issues and blockers

See [known-issues.md](known-issues.md), including ISSUE-001: remote inventory differs from the preserved historical local map. ISSUE-003 resolved; ISSUE-004 tracks FPGA integration and owner-routing follow-up. ISSUE-005 records a source-derived installer interruption recovery gap in cirnet-rules; NV-004 corrective recovery fixtures passed in the tested scope per agent evidence and reviewed source/CI at 56ce084; independent local reproduction NOT_RUN. It was originally recorded without the owner's intended persistence confirmation and is retained for traceability. On 2026-12-03 the owner explicitly approved and requested [NV-004](tasks/nv-004.md), which now includes the recovery gap; ISSUE-005 remains OPEN pending final acceptance; its historical canonical record is unchanged. DEC-008 prevents repeating unsolicited persistence. Product issue inventory is not yet reconciled; do not infer that the project is issue-free.

## 7. Next priorities

- NV-010 and NV-011 completed; next product priority is separately scoped performance optimization on the accepted canonical CSEP baseline. No new task ID or implementation authority; production, historical recovery and distribution remain separate.

- Owner reports the fresh-chat repeat of the earlier review request did not create a Task or update Context under DEC-008. Cross-account behavior remains unverified. Import revised instructions for calendar paths explicitly.
- Resolve ISSUE-001 from actual local checkout evidence, preserving all paths until confirmed.
- Use the approved Chat A/B workflow for NV-005 focused performance verification, then separately review NV-004 acceptance; Work Prompt only on explicit request.
- Reconcile actual product state, active decisions and historical development only from relevant authoritative records, without claiming unverified completion.
- Each additional ChatGPT account must be configured and authorized separately; actual cross-account synchronization not tested by this baseline.
