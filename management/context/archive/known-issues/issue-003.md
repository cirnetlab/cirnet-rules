## ISSUE-003 — Rules verification guidance after architecture synchronization

- Discovered: 2026-12-03.
- Status: RESOLVED (follow-up CI completed successfully; documentation/toolkit scope).
- Baseline: cirnet-rules c2637b2685e9b4fdb25cd4a8c73afac01a31d8b3. The EN/VI toolkit-verification guides claimed all six snapshots still matched the original checkout; distribution guides named only the old Simulator for simulation owner-check selection. Canonical architecture and routing were already updated.
- Impact: inaccurate provenance and risk of selecting a legacy workflow as NHSPICE verification.
- Fix: [66f7d0dcd57d6e3dc08f7df38e1cefd4df54c337](https://github.com/cirnetlab/cirnet-rules/commit/66f7d0dcd57d6e3dc08f7df38e1cefd4df54c337); update distribution and toolkit-verification EN/VI, translation digests and Unreleased changelog. Preserve historical Simulator workflow/evidence and all execution tooling, rules, tests, local paths and architecture snapshots.
- Verification: exact candidate tree diff contains five documentation files; readback and English source hash checks PASS. Original Rules CI 47100615815 completed successfully on Windows and Ubuntu; follow-up [CI 47105076583](https://github.com/cirnetlab/cirnet-rules/actions/runs/47105076583) in progress at observation. Local check-docs and product runtime NOT_RUN. Close only with adequate evidence from follow-up checks.
- Related: NV-003, DEC-007.

- Follow-up: Rules [CI 47105076583](https://github.com/cirnetlab/cirnet-rules/actions/runs/47105076583) and Context [CI 47105345640](https://github.com/cirnetlab/cirnet-context/actions/runs/47105345640) both completed successfully. ISSUE-003 is resolved in its documented scope.

## Legacy register evidence (2026-12-03)

| Issue ID | Resolution date | Fix revision / artifact | Verification | Remaining limitations |
| --- | --- | --- | --- | --- |
| ISSUE-003 | 2026-12-03 | [66f7d0d](https://github.com/cirnetlab/cirnet-rules/commit/66f7d0dcd57d6e3dc08f7df38e1cefd4df54c337) | [CI PASS](https://github.com/cirnetlab/cirnet-rules/actions/runs/47105076583) | Documentation/toolkit only; product migration NOT_RUN |
