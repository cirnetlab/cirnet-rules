## ISSUE-001 — Remote inventory differs from local map

- Discovered: 2026-12-03.
- Status: OPEN.
- Evidence: authenticated GitHub listing for cirnetlab returned 45 visible repositories; the next page at offset 45 returned zero. The unchanged local repository map is dated 2026-11-29 and records 38. Eight visible names are not mapped: cirnet-context, cirnet-graphics-2d, cirnet-graphics-3d, cirnet-schematic, cirnet-qpack, cirnet-tcq-protocol, cirnet-qif, cirnet-go-ossfuzz-seeds. The historical name cirnet-command-docs was not visible in that listing.
- Limitation: visibility is account-scoped. This does not establish local checkout presence, deletion, renaming or organization-wide completeness beyond the returned listing.
- Impact: Work Prompts may require candidate-path verification for new names; do not assume that a remote name proves a local path.
- Next action: verify local paths, origins and revisions with the owner; synchronize an approved corrected Project Sources map only after confirmation. Preserve the current mirror and all local paths until then.
- Verification: remote comparison observed; local reconciliation NOT_RUN.
- Related: NV-001, [historical repository map](../archive/references/cirnetlab-local-repository-map.md).

## Legacy register evidence (2026-12-03)

| Issue ID | Repository / domain | Symptom or blocker | Status | Task / evidence | Next action |
| --- | --- | --- | --- | --- | --- |
| ISSUE-001 | Organization inventory / local repository map | 45 visible remote repositories versus 38 in historical map | OPEN | NV-001; GitHub authenticated listing, 2026-12-03 | Verify actual local checkout inventory and identity before synchronizing the map. |
