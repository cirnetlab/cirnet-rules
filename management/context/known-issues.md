# CIRNETLAB — Active issues and blockers

<!-- context-layout: calendar-v2 -->

Last updated: 2026-12-03

Open records only; calendar link indexes: `known-issues/YYYY/MM/DD.md` (original discovery date). Resolved records remain at `known-issues/issue-NNN.md`. An empty index is not evidence of absence of defects.

| Issue | Status | Title |
| --- | --- | --- |
| [ISSUE-001](known-issues/issue-001.md) | OPEN | Remote inventory differs from local map |
| [ISSUE-004](known-issues/issue-004.md) | OPEN | FPGA integration and owner-routing architecture mismatch |
| [ISSUE-005](known-issues/issue-005.md) | OPEN | Installer interruption recovery gap |

## 3. Issue record template

Use a stable ISSUE-NNN ID and retain history. Populate an issue detail only when warranted; reference tasks instead of duplicating their contents.

- ID / title / discovered date:
- Repository, affected capability, severity / impact:
- Status: OPEN / INVESTIGATING / BLOCKED / RESOLVED / CLOSED (only on evidence).
- Observed symptom and reproduction (environment, input, revision, logs):
- Expected behavior:
- Confirmed cause / suspected causes (distinguish evidence from hypothesis):
- Blocker / prerequisites:
- Fix or mitigation, affected revisions:
- Verification: PASS / FAIL / NOT_RUN / BLOCKED; exact commands, environment, evidence:
- Regression risks, remaining limitations and next action:
- Related task, decision, changelog entry, source commit:

Update existing records before creating duplicates. A workaround is not a verified root-cause fix; a closed record must link actual resolution evidence.
