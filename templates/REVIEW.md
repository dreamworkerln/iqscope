# <Review title>

## Metadata

```json
{
  "id": "<allocated REVIEW-ID>",
  "title": "<actual title>",
  "type": "<review type>",
  "status": "IN_PROGRESS",
  "verdict": "NOT_ISSUED",
  "reviewer": "<actual reviewer>",
  "review_mode": "<INDEPENDENT or SELF_REVIEW or UNKNOWN>",
  "created": "<actual YYYY-MM-DD>",
  "updated": "<actual YYYY-MM-DD>",
  "target": {
    "repository": "<actual repository locator>",
    "commit": "<full verified SHA>",
    "checkout": "<CLEAN or DIRTY>"
  }
}
```

## Scope

<Actual target/base, scope/exclusions, goals and supplied materials. DIRTY
requires target.snapshot_evidence. Optional fields follow policy.>

## Governing Contracts

<Requirements, specifications, ADR, tests; explain if none.>

## Audit Coverage

| Direction | Method / scope | Status | Evidence / limitations |
| --- | --- | --- | --- |
| <applicable direction> | <actual method> | <COMPLETE/PARTIAL/NOT_CHECKED/OUT_OF_SCOPE/NOT_APPLICABLE> | <actual evidence> |

<!-- For standalone WF-21 add both Metadata fields:
"audit_profile": "ARCHITECTURE_COVERAGE", "audit_scope": "DELTA|SUBSYSTEM|FULL"
(select one scope). Type must be ARCHITECTURE_REVIEW. Replace the illustrative
Audit Coverage row with exactly one row for each of DOC_TO_CODE, CODE_TO_DOC,
L1_L4, CONTRACT_SEMANTICS, STATUS_EVIDENCE, NORMATIVE_ROUTES, ADR_TODO, CHECKS.
Optional additional distinct directions. Start NOT_CHECKED; record actual
methods and evidence/limits; justify exclusions. COMPLETE requires Mechanism
inventory. For other reviews omit the profile and inapplicable section. -->

## Mechanism inventory

<WF-21 only: registered inventory and independently discovered production
inventory, comparison, methods/scope/limits and findings or links to details.
Do not treat SYSTEM_MAP as the independent source inventory.>

## Findings

<!-- Illustrative finding structure only. Do not retain fictitious F001.
Each real finding uses one heading and JSON followed by all six labels. -->

### F001 — <Actual finding title>

```json
{"id":"F001","severity":"<severity>","confidence":"<confidence>","type":"<finding type>","origin":"<origin>","acceptance_blocking":false}
```

**Location:** <actual paths and scope>

**Governing Contract:** <actual contract or justified unknown>

**Failure Scenario:** <conditions and observed/derived behavior>

**Impact:** <consequences>

**Evidence:** <methods, result, links, confidence limits>

**Acceptance Criteria:** <observable corrected behavior or needed check>

## Validation

<Actually performed and unrun methods; compact evidence and external locator.>

## Assessment

<Scoped verdict rationale; change metadata only when actually issued.>

## Limitations

<Explicit untested/missing/excluded scope; state none known if appropriate.>

<!-- Remove unused sections, all placeholders and examples. IAR requires
Audit Coverage; COMPLETE requires Findings (`No findings established.` if
none),
Assessment, Limitations. Optional Finding Triage, Previous Findings
Reassessment, Addenda, Import Limitations follow REVIEW_MANAGEMENT_POLICY.
RETRACTED triage includes reason and evidence reference.
Never fabricate finding, verdict, provenance or verification. -->
