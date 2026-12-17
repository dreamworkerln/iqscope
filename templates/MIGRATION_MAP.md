# Migration coverage map

- Source project/root:
- Source ref/full HEAD and checkout state:
- Target template version/revision:
- Destination revision (record actual checkpoint after commit):
- Approved migration scope and permissions:
- Baseline checks / known limitations:

| Old path + section / lines | Kind / stable ID | Destination + section | Action | Completeness / evidence | Status |
| --- | --- | --- | --- | --- | --- |
| <source> | <requirement/ADR/rule/TODO/REVIEW/evidence/history> | <target> | <copy/move/link/merge/preserve/supersede> | <diff/hash/manual review> | Pending |

Include all substantive source sections, numerical constraints, units,
formulas, examples, gates, exceptions, tests/metrics and historical context.
For a merge list each source, not only the dominant one. Never silently
drop a conflict. Record unique information in old inventories/plans/progress.

## Identity and record mapping

| Legacy ID / source | Canonical ID / main file | Original status / verdict | Normalized fields / limitations | References checked |
| --- | --- | --- | --- | --- |

Preserve IDs within the project, historical review target/verdict, dates,
negative evidence, retired numbers and reservations. Do not invent missing
facts or new acceptance. Map external imports with original provenance.
Unresolved status mappings remain explicit in coverage/conflicts.

## P7/1 architecture and normative coverage (when migrating to P7)

| Stable mechanism ID / original owner | Active / retired | L1 and L2/L3/L4 destinations | Old vs new status/scope | Code-side inventory and limitations |
| --- | --- | --- | --- | --- |

| Required route / project rule | Old location | New local target / route from L0 | Preservation / unresolved |
| --- | --- | --- | --- |

For legacy CLOSED TODO record baseline SHA and original acceptance evidence in
Identity and record mapping; do not infer eligible legacy by date alone. Record
actual ADR relation provenance and keep old review reports without fabricated
WF-21 profile. Track all ambiguous identities and project-specific differences.

## Evidence and external references

| Original locator / exact target | Destination locator | Identity check | Availability / limitations |
| --- | --- | --- | --- |

Do not copy raw data unnecessarily. Preserve original evidence identity;
distinguish verified content from inaccessible or unverified storage.

## Conflicts and open decisions

| Source A | Source B | Impact | Owner resolution / status |
| --- | --- | --- | --- |

## Final checks

- Coverage and semantic preservation:
- ID/dependency/triage/inventory and link checks:
- Evidence availability/identity (actual scope):
- Source/test/CI diff and permission boundaries:
- Navigation/reuse trials and handoff:
- Unresolved scope / actual publication status:

Record actual commands, revisions, results and limits; a template is not
evidence. See MIGRATION.md in the methodology repository for the procedure.
