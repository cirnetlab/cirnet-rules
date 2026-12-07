# Approved tasks

Chat A creates a task or amends its requirements only after the owner explicitly approves the actionable objective, scope and acceptance AND explicitly requests creating/saving it. Discussion, findings, agreeing a solution, or asking for a prompt alone do not authorize persistence. Existing-task outcome updates also require explicit event persistence authority (AGENTS.md §1.1). Chat B reads the exact approved file and applicable Work Prompt Skill; it does not silently expand scope. Chat A reviews and records the actual outcome. The Coding Agent's execution checkpoint remains separate.

- Copy [template.md](template.md) to the next available nv-001.md, nv-002.md, etc., after checking the current inventory. IDs are stable, never recycled or renumbered. Template is not a live task.
- Keep the approved requirements, decisions, exclusions, preservation constraints and acceptance criteria explicit. Include only relevant evidence; link reports in product repositories and accessible checkpoints instead of copying full logs.
- Status: APPROVED, IN_PROGRESS, IN_REVIEW, COMPLETED, BLOCKED, CANCELLED. Do not infer status from prompt drafting or elapsed time. Follow the event matrix in [AGENTS.md](https://github.com/cirnetlab/cirnet-context/blob/bbe97ecb7cd8ffd0bc24dd3128b3b34bebb862bf/AGENTS.md).
- For changed requirements, retain the original and approved deltas with approval source. On completion, link exact revisions and scoped verification; update project-state and changelog together.
- No ID is reserved by the template. Use the current inventory to allocate the next unused ID. NV-001 is the actual context tooling task, not a sample.

Use exact metadata labels and nine template section headings. Dates are ISO YYYY-MM-DD. In the acceptance table, each actual criterion has an observable evidence requirement and a result PASS, FAIL, NOT_RUN or BLOCKED. An open task must be indexed in project-state.md with matching status; closed tasks stay in their task record and history, not in the open index. For eligible writes use the event-marker convention and CLI plan/validation when available.
