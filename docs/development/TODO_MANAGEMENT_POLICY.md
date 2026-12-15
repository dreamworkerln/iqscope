# TODO Management Policy

Единая каноническая запись инженерной задачи. Общий workflow и Definition of
Done — [WORKFLOW](WORKFLOW.md); evidence — [EVIDENCE_POLICY](EVIDENCE_POLICY.md);
нормативная архитектура — [DOCUMENTATION](DOCUMENTATION.md).
ROADMAP — стратегические цели, TODO — работа, inventory — производный обзор и
ручной согласованный порядок, PROGRESS — заменяемый текущий checkpoint.
Техническая готовность не является разрешением на работу.

## Records and identity

Одна задача — один каталог todos/TODO_NNN_NAME/TODO.md, архив —
todos/archive/TODO_NNN_NAME/TODO.md. NAME — стабильный ASCII slug A–Z, 0–9,
underscore, без крайних underscore, до 80 символов. ID — TODO_001, TODO_999,
TODO_1000 и далее: положительное число, минимум три цифры, без лишних нулей.
Title может меняться без смены ID/каталога. Дополнительные DESIGN.md, PLAN.md,
HISTORY.md, experiments/, evidence/ создаются при необходимости и связаны
из TODO.md. Не делать второй основной документ; evidence — компактные
результаты, не полные run/logs. Общие материалы не копировать.

Перед созданием — Task Deduplication Gate: найти по active/archive TODO,
findings, симптомам, aliases, контрактам, исходникам, тестам и evidence.
Определить reuse/extension/new independent scope. Изменение принятого scope
согласовать. Checklist не превращать автоматически в независимые задачи.

ID не перенумеровывать и не переиспользовать. Проверить общий coordination ref,
все active/archive records, retired и reservations; обычный ID = max occupied + 1.
Опциональный todos/ID_RESERVATIONS.json:

```json
{"retired":[{"id":"TODO_018","reason":"Previously issued, no record retained"}],"reservations":[{"from":50,"to":59,"owner":"agent-cache","created":"2026-12-14"}]}
```

Диапазоны положительные, inclusive, непересекающиеся, заранее согласованы
на общем ref; неиспользованные номера заняты. Из своего диапазона брать
минимальный свободный, не retired; при исчерпании остановиться. Assignee не
lock и не доказательство владения диапазоном. Перед интеграцией веток
повторить проверку; локальный checker не видит чужие независимые ветки.

## Metadata

UTF-8 Markdown: H1, затем одна секция ## Metadata с одним fenced json object.
Strict JSON: no duplicate keys, unknown fields, NaN/Infinity, comments,
trailing commas. Boolean не integer. Dates Gregorian YYYY-MM-DD,
created <= updated; title nonempty single line. Неиспользуемые optional
fields опускать; null не использовать. Arrays typed, без duplicate IDs.
Примеры в других sections не являются metadata.

| Required | Type |
| --- | --- |
| id | TODO-ID |
| title | string |
| design | DRAFT / ACCEPTED |
| execution | OPEN / IN_PROGRESS / PARTIAL / IMPLEMENTED / CLOSED / CANCELLED / SUPERSEDED |
| verification | NOT_RUN / PARTIAL / PASS / FAIL / INCONCLUSIVE |
| created, updated | dates |

| Optional | Type / condition |
| --- | --- |
| milestone, priority | nonempty string, project policy |
| depends_on | array TODO-ID, hard dependencies |
| blockers | array {reason,since} (date) |
| deferred | {reason,since}, owner decision |
| superseded_by | TODO-ID, required at SUPERSEDED |
| cancellation_reason | nonempty string, required at CANCELLED |
| assignee | string |
| tags | array strings |
| origin_findings | array full REVIEW-ID/F-ID, current backlinks |
| validation_gates | array of objects below |

Gate object: id (unique local [A-Z][A-Z0-9_]*), required (boolean),
result (NOT_RUN/PARTIAL/PASS/FAIL/INCONCLUSIVE/NOT_APPLICABLE);
optional evidence (relative path to compact Markdown record, optional anchor),
reason. Evidence required for recorded result other than NOT_RUN; reason
required at NOT_APPLICABLE (may link justification in TODO).
No direct external raw path as gate evidence; use compact record and locator.
No stored readiness, archive flag, percentage, AC/plan duplication.

## Body and lifecycle

Every task: ## Description. Before authorized implementation: accepted
## Scope and ## Acceptance Criteria with stable local AC-01, AC-02 etc;
plan where needed; actual contracts/requirements, non-goals, reuse and
constraints. AC observable, no unilateral weakening. DRAFT + IN_PROGRESS
can be authorized design work, not implementation. PARTIAL requires
## Progress (completed and remaining). CLOSED requires ## Result,
scope/AC, gates/evidence and DoD/approval checkpoint. CANCELLED reason;
SUPERSEDED reason, transferred scope and replacement. Do not invent
empty sections; link substantive details from main record. AC definitions
may be in the main Acceptance Criteria section or directly linked local
Markdown (optional heading anchor, including sections of the same file;
no recursive search). IDs remain unique
within the task; links in a local AC definition may supply its details
without defining another AC. Overlapping references to one definition
count once. The same ID defined on distinct lines or in different files
is a duplicate.

Design DRAFT -> ACCEPTED only by approval; material revision returns
to DRAFT with prior decision preserved. Execution OPEN -> IN_PROGRESS
-> PARTIAL or IMPLEMENTED -> CLOSED; PARTIAL -> IN_PROGRESS;
IMPLEMENTED -> IN_PROGRESS for fixes. CANCELLED/SUPERSEDED terminal with
reason/replacement. Implementation and verification independent:
IMPLEMENTED + FAIL is valid. Verification derived from applicable
mandatory gates: any FAIL first, all PASS, all NOT_RUN, any INCONCLUSIVE,
otherwise PARTIAL. No applicable mandatory gate is not PASS; early task
can omit gates, closure requires nonempty applicable required set.
Additional gate failure is not automatically blocking unless it proves
a contract/AC violation. No whole-task NOT_APPLICABLE.

## Dependencies and scheduling

Hard deps must be CLOSED; IMPLEMENTED + PASS not enough. Missing ID,
self-dependency, cycles, supersession cycles are errors. Never auto-follow
replacement after predecessor cancelled/superseded; review scope and
explicitly rewire. Resolved blockers/defer removed from metadata, preserve
significant facts. Scheduling derived, not stored:
terminal -> no state; deferred -> DEFERRED; external blocker or
cancelled/superseded dependency -> BLOCKED; other unfinished dependency
-> WAITING; otherwise READY. Show all reasons. Invalid graph cannot yield
READY. DRAFT READY only permits separately authorized design work.

Historical CLOSED dependent of a reopened task remains CLOSED with
WARNING and impact review; new closure requires dependencies satisfied.
Do not mass reopen. Review gate checks IMPLEMENTED candidate before
closure, not a hard CLOSED dependency on a task requiring that review.
A logical acceptance cycle may not be detected by graph checker; consistency
gate must assess it. Later metadata-only changes do not force endless
review of review itself; assess relevance and preserve actual SHA.

## Closure, changes and archive

Closure requires ACCEPTED + IMPLEMENTED + PASS, all applicable mandatory
AC/gates/DoD, hard dependencies CLOSED, current sufficient evidence,
docs sync and owner/delegated authority. Checker never closes automatically.
Preserve dated closure checkpoint, exact accepted revision, decisions and
evidence. Historical acceptance is not new acceptance of modified code.
An invalidated review verdict cannot support new PASS; historical CLOSED
with affected gate requires WARNING and impact assessment.

Reopen same ID if original scope incomplete, preserve reason/date/old
acceptance/remaining work and analyze dependents. Later regression or
independent scope usually new task after dedup. Supersession explicitly
states replacement and transferred scope; cancellation records reason.
When a tracked finding loses coverage by cancellation/supersession or
scope change, reassess; no automatic rewiring; update reciprocal current
links and preserve previous mapping/reason in history. See
[REVIEW_MANAGEMENT_POLICY](REVIEW_MANAGEMENT_POLICY.md).

Archive optional, terminal only: move whole directory to todos/archive/,
preserve ID/slug, update incoming/outgoing paths and inventory, include in
search/dependencies/dedup. Reopening returns it to active. No evidence
deletion/move of shared external run. Git records routine edits; significant
decisions/checkpoints belong in TODO/details/evidence.

## Inventory and CLI

[TODO_INVENTORY](../../TODO_INVENTORY.md): manual Agreed Next-Action Order
(nonterminal tasks, future WAITING/BLOCKED/DEFERRED allowed) and generated
table including archive (ID link, Title, Design, Execution, Verification,
Scheduling). Exact markers BEGIN/END GENERATED TODO INVENTORY as HTML
comments. Preserve manual bytes, deterministic numeric order; stale
terminal next action warning. Order does not authorize implementation.
PROGRESS is short operational snapshot, preserve unique facts before rewrite.

CLI (Python 3.9+, stdlib, offline; availability see project README):
Task commands below are implemented. Both domain CLIs share review/triage
validation and evidence structure checks. Evidence verifies declared selected
files, with optional --hash for size/SHA-256; see
[EVIDENCE_POLICY](EVIDENCE_POLICY.md).
Search follows linked Markdown inside each task directory, including archive;
it does not traverse unrelated records, source trees or external journals.
```text
python3 tools/tasks.py [--root PATH] check|index|ready|blocked|graph
python3 tools/tasks.py [--root PATH] show TODO_042
python3 tools/tasks.py [--root PATH] search "cache"
python3 tools/tasks.py [--root PATH] new "Title" --description "Actual problem" [--slug NAME] [--reservation-owner OWNER]
python3 tools/tasks.py [--root PATH] evidence TODO_042 [--hash]
```
Default root cwd, not inferred parent Git root. All read-only except index
and new. New creates DRAFT/OPEN/NOT_RUN with authorized real description,
exclusive directory/main file, does not overwrite or auto close.
Index updates generated block only, no write on malformed source/markers
or detected concurrent edits; same-dir temporary + atomic replace with
source/current checks, no distributed lock/cross-file transaction.
Check validates schemas, IDs, dependency graphs, states, gates, archive,
evidence references, triage backlinks, stale inventory/next-action and
current PROGRESS references. ERROR/WARNING/INFO/SKIPPED; exit 0 no formal
errors, 1 integrity, 2 usage/config/unavailable explicit check. No code
execution from records. Missing external storage ordinary SKIPPED.
Use docs.py check for Markdown paths; manual semantic/permission checks
remain. Update task/evidence -> index -> PROGRESS -> checks -> authorized
save/publish; report partial writes or blocked checks honestly.
