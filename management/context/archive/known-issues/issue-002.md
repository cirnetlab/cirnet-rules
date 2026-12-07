## ISSUE-002 — Context workflow edge cases

- Discovered: 2026-12-03.
- Status: RESOLVED (scoped implementation and simulation verification).
- Baseline: b0eea2455374c7f9d3a20de346692561372190eb, scripts/context.py.
- Observations: prompt retrieval accepted closed/blocked task status and did not resolve task-linked decision/issue definitions; the map payload included unrelated rows. A required State file had to change even when the reconciled summary was identical. Completion or issue events could replace previously approved task intent. The website policy reference was included in the Project Sources sync scope. The character budget compared a different JSON representation from the emitted one.
- Impact: risk of stale or overbroad handoffs, duplicated context, lost approved requirements and misleading static comparison.
- Fix candidate: gate executable handoff by status, resolve linked definitions and relevant map rows including cirnet-rules, bound the emitted JSON, reconcile identical State without writing it, preserve approved task intent, separate the website policy reference from the Sources export comparison.
- Verification: NV-002; first run 47070689249: 17/17 tests and six isolated cycles; second run [47071050524](https://github.com/cirnetlab/cirnet-context/actions/runs/47071050524), implementation revision 28ab1d8fe51985820e2d483e0e13d026ad25e1c9: 19/19 tests and six further isolated cycles, zero validation/audit errors or warnings. The follow-up evidence-field and budget cases passed. Independent website/account and real product execution remain NOT_RUN.

- Follow-up review: the completion evidence regex could consume the next implementation bullet when the Evidence reference value was blank. Require a non-placeholder value on that same line; verify actual evidence independently. Also check the acceptance table header and serialized JSON budget boundary.

## Legacy register evidence (2026-12-03)

| Issue ID | Resolution date | Fix revision / artifact | Verification | Remaining limitations |
| --- | --- | --- | --- | --- |
| ISSUE-002 | 2026-12-03 | [28ab1d8](https://github.com/cirnetlab/cirnet-context/commit/28ab1d8fe51985820e2d483e0e13d026ad25e1c9) | NV-002; [CI](https://github.com/cirnetlab/cirnet-context/actions/runs/47071050524), 19 tests PASS | Structural and simulated workflow scope only; independent Chat/Agent operation NOT_RUN |
