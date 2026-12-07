## ISSUE-004 — FPGA integration and owner-routing architecture mismatch

- Discovered: 2026-12-03.
- Status: OPEN (source fix committed; new CI pending).
- Baseline: cirnet-rules 66f7d0dcd57d6e3dc08f7df38e1cefd4df54c337. FPGA EN/VI still assigned default simulation to C++ and referenced Studio; the active routing conflated cirnet-project and cirnet-project-manager and described only opaque CAD assets in Project Format 1.0.
- Evidence: Project Manager f8185d6cc02cea9835f2b033092de50ac82f0adf ownership-v0.1.md distinguishes local lifecycle from server authority. Project e0edadee23c39077dd8eac56e02c195e901747d9 is a placeholder. Format d552c3ae276c97552b46e25bd5e107316987dd8f documents registered .circad in Manifest 1.1, .cir3d assembly and legacy asset preservation. CAD 73665b17f6c9dcebfddd2e9e560705e9568c529f is a placeholder. These are source observations, not runtime qualification.
- Fix: [fc939671ad5435c8fd4002e8d7d3eda091e0d7be](https://github.com/cirnetlab/cirnet-rules/commit/fc939671ad5435c8fd4002e8d7d3eda091e0d7be); align FPGA integration and ADR-020, policy, routing, verification provenance, bilingual hashes and Unreleased history. Keep the four approved architecture files untouched per owner; preserve FPGA sections 1–33 and 36–37 and 20 other ADRs exactly, all owner table keys/selectors, historical documents and all scripts/tests.
- Verification: scoped candidate tree contains ten documentation/manifest edits; ref readback and static checks PASS. [Rules CI 47108364906](https://github.com/cirnetlab/cirnet-rules/actions/runs/47108364906) in progress. Local checks, product builds/migration and HIL NOT_RUN.
- Next action: verify CI at the fixed revision before closure. No product ownership transfer or retirement authorized.
- Related: NV-003, DEC-007.

## Legacy register evidence (2026-12-03)

| Issue ID | Repository / domain | Symptom or blocker | Status | Task / evidence | Next action |
| --- | --- | --- | --- | --- | --- |
| ISSUE-004 | cirnet-rules / FPGA and owner routing | Superseded simulator/Studio guidance, Project Manager alias and stale CAD format boundary | OPEN | NV-003; [fix fc93967](https://github.com/cirnetlab/cirnet-rules/commit/fc939671ad5435c8fd4002e8d7d3eda091e0d7be) | Source fix committed; verify follow-up CI before closing. |
