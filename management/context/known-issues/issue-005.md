## ISSUE-005 — Installer interruption recovery gap

- Discovered: 2026-12-03.
- Status: OPEN (static source finding; runtime reproduction NOT_RUN).
- Repository and baseline: cirnet-rules fc939671ad5435c8fd4002e8d7d3eda091e0d7be, distribution.
- Evidence: [InstallSupport.psm1 lines 328–368](https://github.com/cirnetlab/cirnet-rules/blob/fc939671ad5435c8fd4002e8d7d3eda091e0d7be/scripts/distribution/InstallSupport.psm1#L328-L368) writes a backup receipt before applying multiple target changes; [lines 506–558](https://github.com/cirnetlab/cirnet-rules/blob/fc939671ad5435c8fd4002e8d7d3eda091e0d7be/scripts/distribution/InstallSupport.psm1#L506-L558) uses in-process catch/finally rollback. An abrupt process termination between writes can bypass that rollback. [Lines 374–457](https://github.com/cirnetlab/cirnet-rules/blob/fc939671ad5435c8fd4002e8d7d3eda091e0d7be/scripts/distribution/InstallSupport.psm1#L374-L457) require every destination to match its intended post-install hash before restore, so a mixed before/after state is rejected. This is a source-derived failure path, not an observed local incident.
- Impact: interrupted installation may leave mixed Rules/Skills and ownership state; routine restore may be blocked even with a valid backup.
- Proposed mitigation: explicit interrupted-transaction recovery using validated receipt/ownership, classify before/after/conflict per file, preserve unrelated bytes and reject third-party changes; test killed installer in isolated fake home. Preserve existing rollback and permission gates. No implementation task approved. Owner later reported the unsolicited persistence of this finding; retain the record/history, but do not treat it as authorized work or automatically create a task. DEC-008 narrows future persistence authority.
- Verification: Rules [CI 47108364906](https://github.com/cirnetlab/cirnet-rules/actions/runs/47108364906) PASS; targeted abrupt termination and mixed-state recovery NOT_RUN. Not related to NV-003 architecture acceptance.

## Legacy register evidence (2026-12-03)

| Issue ID | Repository / domain | Symptom or blocker | Status | Task / evidence | Next action |
| --- | --- | --- | --- | --- | --- |
| ISSUE-005 | cirnet-rules / distribution | Interrupted install can leave a mixed before/after state that normal restore rejects | OPEN | [Source](https://github.com/cirnetlab/cirnet-rules/blob/fc939671ad5435c8fd4002e8d7d3eda091e0d7be/scripts/distribution/InstallSupport.psm1#L374-L457); runtime NOT_RUN | Reproduce in isolated fake home; review bounded recovery design. |
