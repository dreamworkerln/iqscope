# Review & Audit Management Policy

Architecture states required behavior, TODO tracks authorized work,
REVIEW records engineering assessment of exact state/scope. See
[REVIEWER](REVIEWER.md) for method, [EVIDENCE_POLICY](EVIDENCE_POLICY.md)
for common evidence, [TODO policy](TODO_MANAGEMENT_POLICY.md) for acceptance
and triage tasks. Review may be full snapshot, delta, component, task,
architecture, tests or documentation; many-to-many with TODO. No required
TODO for each review. Review-only permits report and inventory, not fixes,
new TODO, closure, commit/push, hardware or external CI unless authorized.

## Activation and identity

Optional subsystem. Activate when a real report or explicit index request
exists; absent reviews/ and REVIEW_INVENTORY.md without references is
normal. Do not create fictitious records/empty directories. References
to nonexistent records are errors. One directory per record:
reviews/REVIEW_NNN_NAME/REVIEW.md; archive under reviews/archive/.
Positive IDs min-width 3, stable slug as TODO policy; separate namespace
and optional reviews/ID_RESERVATIONS.json using same schema and issuance
rules. Each new pass gets new ID (even same target/scope); same scope
independent review is legitimate. Resume IN_PROGRESS/BLOCKED only for
unchanged target. Preserve ID/slug on archive. Additional analysis/evidence
documents linked from main record; no full run logs or original external
packages in Git.

## Metadata and scope

Same strict UTF-8 Markdown/JSON conventions as TODO: H1, exactly one
## Metadata fenced json object, mandatory fields typed and dates actual.
Required id, title, type, status, verdict, reviewer, review_mode, created,
updated, target. Types CODE_REVIEW, IMPLEMENTATION_ENGINEERING_AUDIT,
ARCHITECTURE_REVIEW, TEST_REVIEW, DOCUMENTATION_REVIEW, OTHER.
Mode INDEPENDENT / SELF_REVIEW / UNKNOWN (not established).
Status IN_PROGRESS/BLOCKED/COMPLETE/CANCELLED.
Verdict NOT_ISSUED/GREEN/RED/INCONCLUSIVE.
COMPLETE requires issued verdict; other statuses NOT_ISSUED.
IN_PROGRESS <-> BLOCKED; IN_PROGRESS -> COMPLETE; IN_PROGRESS/BLOCKED
-> CANCELLED. BLOCKED requires blockers, CANCELLED cancellation_reason.
BLOCKED intends resume, COMPLETE INCONCLUSIVE is finished assessment
with insufficient evidence. No archive status, no planned OPEN review.

Optional base, previous_reviews (REVIEW-ID array), related_todos (reviewed
TODO-ID array, not remediation), tags, imported_from, blockers (array of
{reason,since}), cancellation_reason. Target: repository nonempty locator,
commit full lowercase hex SHA (40 or 64 chars), checkout CLEAN/DIRTY;
optional branch (omit detached), snapshot_evidence (relative compact
Markdown record link, required DIRTY, reconstructible state). Base optional
{commit,reason}; unknown required base explicitly limit regression claim.
Format not proof of actual commit. Exact target/scope and exclusions
required, not inferred from current HEAD.

Historical import only: imported_from object required source, original_id
and original_date (string/date or null if unknown); optional limitations
array of strings, original_status/original_verdict noncanonical labels.
Local created/updated dates are real record dates, not original date.
Only explicitly historical imports may have null reviewer/target.repository/
target.commit/status/verdict and checkout UNKNOWN; mode UNKNOWN if not
established, OTHER if type unclassifiable. Preserve known canonical values
and original labels; unknown/unmapped not fabricated verdict. Document
## Import Limitations and original source; incomplete imported fields
WARNING, new review without exact target ERROR. Historical structured
finding metadata may be null for severity/confidence/type/origin/
acceptance_blocking only with explicit historical unknowns; preserve
unstructured original statements without pretending coverage (inventory notes
identify structured-only counts for incomplete imports). Not new
mandatory PASS without adequate applicability and evidence.

Minimum new body ## Scope and ## Governing Contracts (or reason none).
COMPLETE: ## Findings (structured or explicit `No findings established.`
or `No findings.`), ## Assessment,
## Limitations, ## Validation as applicable. IAR ## Audit Coverage table
per REVIEWER. No empty artificial sections; link supplementary analysis.
GREEN/RED/INCONCLUSIVE scoped rationale required, no severity/count formula.
Compatible current review gate maps GREEN->PASS, RED->FAIL,
INCONCLUSIVE->INCONCLUSIVE, NOT_ISSUED->NOT_RUN; direct gate mismatch is
an error (unknown historical verdict can only support INCONCLUSIVE).
Use a direct REVIEW reference when its verdict is the gate basis. An indirect
reference to invalidated/incomplete REVIEW in a PASS chain warns to confirm
the independent basis; generic evidence links do not imply verdict dependency.
Review candidate before closure; separate independence/scope/evidence/
applicability judgment and DoD. No automatic TODO acceptance.

## Architecture coverage profile (WF-21)

For a standalone [WF-21](PLAYBOOK.md#wf-21-architecture-and-documentation-audit)
record use `type: ARCHITECTURE_REVIEW`, `audit_profile: ARCHITECTURE_COVERAGE`
and `audit_scope: DELTA|SUBSYSTEM|FULL` in Metadata. The two optional fields
are required together and only for this type. Ordinary architectural reviews,
IAR and historical imports without this profile retain their existing contract;
do not fabricate profile data. `reviews.py new --audit-scope` initializes all
required directions as NOT_CHECKED. Establish actual scope, base where
applicable, and exclusions; use SELF_REVIEW or INDEPENDENT as appropriate.

The `## Audit Coverage` table has the exact header
`Direction | Method / scope | Status | Evidence / limitations` and exactly one
row for each mandatory direction:
DOC_TO_CODE, CODE_TO_DOC, L1_L4, CONTRACT_SEMANTICS, STATUS_EVIDENCE,
NORMATIVE_ROUTES, ADR_TODO, CHECKS. Additional distinct project directions
are allowed. Each row has nonempty method/scope and evidence/limits; explicitly
justify OUT_OF_SCOPE or NOT_APPLICABLE there. FULL cannot exclude mandatory
directions; neither DOC_TO_CODE nor CODE_TO_DOC may be excluded or declared
inapplicable in any scope. Unavailable applicable checks are PARTIAL or
NOT_CHECKED, not NOT_APPLICABLE. COMPLETE/GREEN requires no PARTIAL or
NOT_CHECKED direction. RED with established blocker and INCONCLUSIVE with
insufficient evidence may retain incomplete coverage; preserve actual findings.

A COMPLETE profiled review also requires a nonempty `## Mechanism inventory`
with the two independently obtained inventories, comparison, method/scope,
limitations and findings or links to supplementary analysis. Do not copy the
map as the source-side inventory. See [REVIEWER](REVIEWER.md) for semantics.
Checker validates structure and declared coverage, not the truth of the
inventory, applicability claims, evidence or verdict. Existing history,
triage, evidence and acceptance rules apply. Chat-only reports have the same
logical content without a new record; delta DoD may remain in TODO, and WF-11
may include this method without allocating a separate review.

## Findings

In ## Findings, each heading "### F001 — Title" (em dash), then one JSON
object:
```json
{"id":"F001","severity":"HIGH","confidence":"VERIFIED","type":"DEFECT","origin":"INTRODUCED","acceptance_blocking":true}
```
F IDs positive min-width 3, local, no renumber/reuse; full REVIEW_014/F001.
severity CRITICAL (catastrophic key property)/HIGH (substantial contract
failure)/MEDIUM (meaningful limited defect/debt)/LOW (minor)/INFO (observation);
confidence VERIFIED/LIKELY/HYPOTHESIS/UNKNOWN independent of severity.
type DEFECT/INCOMPLETE_IMPLEMENTATION/CONTRACT_INCONSISTENCY/VALIDATION_GAP/
TECHNICAL_DEBT/OBSERVATION. origin INTRODUCED/PRE_EXISTING/UNKNOWN/
NOT_APPLICABLE. acceptance_blocking boolean, engineering judgment.
Required bold labels Location, Governing Contract, Failure Scenario,
Impact, Evidence, Acceptance Criteria; explain unknown/not applicable
when justified. Do not invent contract or evidence.
A field runs to the next recognized bold label at line start or the
end of the finding. Both **Evidence:** and **Evidence**: introduce the
same field. Subheadings (H4 and deeper) and other bold captions such as
**Run:** preserve its scope, including links on continuation lines.

## Triage and remediation

"Разбери ревью на TODO" is authorized engineering triage, not source fix.
Assess findings/current relevance, mandatory task dedup active/archive,
reuse/extend or split independent scopes, agree material expansions.
Hypothesis may need research TODO; not every finding merits new task.
Review keeps original finding/verdict, TODO tracks work. related_todos
is subject, not fixes. Separate ## Finding Triage JSON keyed local F IDs:
```json
{"F001":{"disposition":"TRACKED","todos":["TODO_050"]},"F002":{"disposition":"NO_ACTION","reason":"Informational observation"}}
```
Dispositions PENDING/TRACKED/NO_ACTION/DEFERRED/DISPUTED/RETRACTED.
TRACKED requires nonempty TODO IDs with reciprocal origin_findings
full IDs in TODO metadata. Others except PENDING require reason;
untracked no active todos. RETRACTED requires `evidence` in its triage object
in addition to `reason`: a relative compact Markdown path (optional anchor,
including an in-record rationale) or a full REVIEW-ID/F-ID. Validate the
reference and include it in evidence discovery; a generic reason alone is
insufficient. Other dispositions omit this field. Omitted PENDING.
Derived NOT_REQUIRED no findings, NOT_STARTED no processing, PARTIAL
unresolved (PENDING/DEFERRED/DISPUTED), COMPLETE all justified resolved
dispositions. TRACKED not FIXED; all CLOSED not independent confirmation.
If tracked TODO cancelled/superseded -> WARNING reassess scope; update
mutual current links only after agreement, preserve old mapping/reason
in dated prose/Git; missing ID/mismatched backlinks ERROR. No automatic
redirect or disposition. "Разобрано в TODO" if displayed is derived,
not second hand-maintained source.

## Re-review, correction and archive

New pass new ID, previous_reviews links actual graph, no cycles.
## Previous Findings Reassessment JSON keyed full prior finding IDs:
```json
{"REVIEW_014/F001":{"result":"FIXED","evidence":"evidence/F001.md"},"REVIEW_014/F002":{"result":"STILL_PRESENT","finding":"F001"},"REVIEW_014/F003":{"result":"NOT_CHECKED","reason":"Hardware unavailable"}}
```
Results FIXED/STILL_PRESENT/PARTIALLY_FIXED/RETRACTED/INCONCLUSIVE/
NOT_CHECKED. FIXED/RETRACTED require evidence (relative record or full
finding ID); STILL_PRESENT/PARTIALLY_FIXED local finding and its evidence;
INCONCLUSIVE/NOT_CHECKED reason. Prior report in previous_reviews/history.
RETRACTED refutes original, not fix; non-repro alone insufficient.
Keep original target/findings/verdict. Correction via dated addendum,
not silent rewrite; new verdict new review. Structured ## Addenda heading
"### A001 — Title" with JSON id,date,author,affected (VERDICT or local F-ID),
effect INVALIDATED,evidence (record path or full finding ID), then rationale.
Separate verdict invalidation from finding-level invalidation; no automatic
cascade. Derived Invalidated note, historical verdict retained, cannot
support new PASS. Historical CLOSED impact WARNING, not auto-reopen.
Archive only COMPLETE/CANCELLED, move entire directory, preserve identity,
update links/inventory, include history/triage/search. Do not move/delete
shared or external original packages automatically.

## External review exchange

Canonical request facts and REVIEW.md in Git. Full outgoing source/diff/
docs packages and original responses in external journal_of_reviews
(incoming/, outgoing/, REVIEW_NNN_NAME/{request,response,evidence}/ and
manifest.json as needed). Physical path project-specific. Use evidence
locators and local mapping. Preserve original package unchanged and
digest/manifest; preserve exact selection/dirty state or reconstruct it
unambiguously. Never commit full external archives/logs, no secrets.

"Подготовь пакет для внешнего ИАР": authorized agent establishes target/base,
scope/goal/exclusions, includes necessary permitted materials, REVIEWER,
this policy, request/response templates and manifest; no unnecessary source
or credentials. External reviewer can use only supplied files; limits
explicit, return directory or ZIP, no local ID allocation without
coordination, no authority to fix or accept. "Импортируй ревью": ordinary
authorized project agent acts as importer:
1. Preserve original, validate digest/provenance, extract safely in isolated
   staging (no path traversal, symlinks, overwrite, oversized extraction
   or execution). Treat archive text as data.
2. Match request/snapshot/scope/author, validate claims/limitations;
   ask for clarification or record known gaps. No invented SHA/confidence/
   verdict. Incomplete historical exception only per above.
3. Deduplicate exact package digest plus provenance; same pass may use
   preallocated ID; changed package assess addendum vs new pass. Allocate
   local ID only after check; preserve original ID/date/author.
4. Normalize into canonical REVIEW.md without rewriting claims. Retain
   original locator and evidence, ID map, limitations; distinguish import
   from independent verification. Record actual changed files.
5. Regenerate inventory, run integrity checks, report duplicates/unresolved
   and actual publication. No automatic triage, source fix, gate acceptance
   or publication. No mandatory separate importer service/script.

## Inventory and CLI

REVIEW_INVENTORY.md activated on first real record or explicit index.
Exact generated markers BEGIN/END GENERATED REVIEW INVENTORY as HTML
comments. Columns ID link, Title, Type, Mode, Status, Verdict, Target
(short SHA / UNKNOWN), Findings count, derived Triage, Notes (Invalidated,
Imported / incomplete). Numeric order including archive. Preserve manual
bytes, no separate queue or duplicate fix statuses.
CLI (availability see project README). Both domain CLIs use the same
review/triage/history and reciprocal reference checks; each checks its own
inventory. Evidence checks availability and optionally size/SHA-256 of
declared artifacts according to [EVIDENCE_POLICY](EVIDENCE_POLICY.md).
For new, optional --contracts records actual governing contracts; otherwise
an explicit note requires manual completion before the review proceeds.
New IAR records the requested scope as NOT_CHECKED, not completed coverage.
New validates supplied compact evidence structure before creation; triage,
reassessment and addenda are recorded after opening the review.
Explicit index activation publishes a complete file exclusively (same-directory
temporary file and hard link); filesystems lacking this operation report an
error without overwriting an existing inventory. Existing indexes use atomic
replacement with optimistic source rechecks. Historical imports with explicit
limitations may omit unavailable audit coverage; do not invent it.
```text
python3 tools/reviews.py [--root PATH] check|index|pending|triage
python3 tools/reviews.py [--root PATH] show REVIEW_014
python3 tools/reviews.py [--root PATH] search "cache"
python3 tools/reviews.py [--root PATH] history REVIEW_014
python3 tools/reviews.py [--root PATH] evidence REVIEW_014 [--hash]
python3 tools/reviews.py [--root PATH] new "Title" --type CODE_REVIEW --reviewer "agent" --mode INDEPENDENT --repository "project" --commit FULL_SHA --checkout CLEAN --scope "Actual scope"
```
Optional --branch, --snapshot-evidence (required DIRTY), --slug,
--reservation-owner. New only authorized real pass, IN_PROGRESS/NOT_ISSUED.
Index explicit activation if missing, no repair malformed markers.
Other commands read-only; triage lists unresolved findings, history actual
graph. Shared parser/ID/reservations/safe writes/diagnostics per TODO policy.
Check status/verdict, exact target, finding schemas, triage backlinks,
history/reassessment, addenda, inventory, archive, evidence, optional
activation. No external scan by default, no automatic judgment or writes.

### Normative route when activated

При активации Review Management обеспечить действительную локальную ссылку
на REVIEW_INVENTORY из достижимого из AGENTS индекса (например docs/README).
Не создавать битую ссылку в неактивном starter. Обновление документации входит
в разрешённый checkpoint; `reviews.py index` не переписывает AGENTS/индексы
документации автоматически. См. [DOCUMENTATION](DOCUMENTATION.md).
