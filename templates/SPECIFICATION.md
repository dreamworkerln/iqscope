# <Subsystem> — technical specification (L3)

- Design: Draft
- Implementation: Planned
- Verification: Not tested
- Scope: <release/feature and exclusions>
- Evidence: <exact revision/scope or none>

## Purpose and boundaries
<Responsibilities, exclusions, dependencies, owner; link card if separate.>

## Contracts and data model
<Public interface, types, units, physical/logical identity, invariants,
validation, versioning, compatibility; canonical values with precise units.>

## Algorithms and state transitions
<Inputs, outputs, formulas and assumptions, states, transitions, edge cases.>

## Execution, ownership and resources
<Producers/consumers, context/thread, lifetimes, memory/queue limits,
synchronization, backpressure, cancellation, shutdown; link shared contracts.>

## Failure handling
<Typed errors, rollback, recovery, partial results, persistence semantics.>

## Diagnostics and performance
<Metric definitions, numerator/denominator, units, sample window, bounds,
mode and overhead, missing values; hard invariants vs empirical targets.>

## Verification and acceptance
<Requirement-to-test mapping, boundary/race/fault cases, test scope and
conditions, performance suites where applicable; not fictional results.>

## Related decisions and sources
<Relative links to requirements, ADR, shared contracts, code/test paths,
evidence and dependencies; unresolved issues and explicit exclusions.>

<!-- Standalone L3 keeps the document-level status fields. For a combined
L2/L3 document use SYSTEM_CARD and a distinct ## L3 heading; demote the
normative subsections to ###. See templates/README.md for scope/status rules. -->
