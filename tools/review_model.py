"""REVIEW schema, history, triage and shared TODO/REVIEW integrity checks."""
from dataclasses import dataclass, field
import re
from urllib.parse import quote

from architecture_support import cells, has_section_content, meaningful
from common import ContractError, fields, nonempty_string, replace_generated, strict_object, valid_date
from markdown_support import Markdown
from record_support import id_number
from record_validation import (FINDING_LABELS, finding_fields, body_section, cell, enum, finding_ref, graph_errors, ids,
                               local_number, reason_since, require, section_lines,
                               string, unique_strings, FINDING)

TYPES = {'CODE_REVIEW', 'IMPLEMENTATION_ENGINEERING_AUDIT', 'ARCHITECTURE_REVIEW',
         'TEST_REVIEW', 'DOCUMENTATION_REVIEW', 'OTHER'}
MODES = {'INDEPENDENT', 'SELF_REVIEW', 'UNKNOWN'}
STATUSES = {'IN_PROGRESS', 'BLOCKED', 'COMPLETE', 'CANCELLED'}
VERDICTS = {'NOT_ISSUED', 'GREEN', 'RED', 'INCONCLUSIVE'}
DISPOSITIONS = {'PENDING', 'TRACKED', 'NO_ACTION', 'DEFERRED', 'DISPUTED', 'RETRACTED'}
UNRESOLVED = {'PENDING', 'DEFERRED', 'DISPUTED'}
REASSESSMENTS = {'FIXED', 'STILL_PRESENT', 'PARTIALLY_FIXED', 'RETRACTED', 'INCONCLUSIVE', 'NOT_CHECKED'}
COVERAGE = {'COMPLETE', 'PARTIAL', 'NOT_CHECKED', 'OUT_OF_SCOPE', 'NOT_APPLICABLE'}
ARCHITECTURE_PROFILE = 'ARCHITECTURE_COVERAGE'
AUDIT_SCOPES = {'DELTA', 'SUBSYSTEM', 'FULL'}
ARCHITECTURE_DIRECTIONS = (
    'DOC_TO_CODE', 'CODE_TO_DOC', 'L1_L4', 'CONTRACT_SEMANTICS',
    'STATUS_EVIDENCE', 'NORMATIVE_ROUTES', 'ADR_TODO', 'CHECKS',
)
COVERAGE_HEADER = ('Direction', 'Method / scope', 'Status', 'Evidence / limitations')
FINDING_FIELDS = {
    'severity': {'CRITICAL', 'HIGH', 'MEDIUM', 'LOW', 'INFO'},
    'confidence': {'VERIFIED', 'LIKELY', 'HYPOTHESIS', 'UNKNOWN'},
    'type': {'DEFECT', 'INCOMPLETE_IMPLEMENTATION', 'CONTRACT_INCONSISTENCY', 'VALIDATION_GAP', 'TECHNICAL_DEBT', 'OBSERVATION'},
    'origin': {'INTRODUCED', 'PRE_EXISTING', 'UNKNOWN', 'NOT_APPLICABLE'},
}
HEADER = ('| ID | Title | Type | Mode | Status | Verdict | Target | Findings | Triage | Notes |\n'
          '| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |\n')
SKELETON = ('# Review Inventory\n\nCanonical reviews: reviews/REVIEW_NNN_NAME/REVIEW.md; includes archive.\n'
            'See [review policy](docs/development/REVIEW_MANAGEMENT_POLICY.md).\n\n'
            '## Generated Review Inventory\n\n<!-- BEGIN GENERATED REVIEW INVENTORY -->\n'
            '<!-- END GENERATED REVIEW INVENTORY -->\n')


def sha(value):
    require(isinstance(value, str) and re.fullmatch(r'(?:[0-9a-f]{40}|[0-9a-f]{64})', value), 'expected full lowercase commit SHA')


def has_section(md, name):
    return any(h.level == 2 and h.title == name for h in md.headings)


def validate_architecture_metadata(m):
    if not ('audit_profile' in m or 'audit_scope' in m):
        return
    try:
        require('audit_profile' in m and 'audit_scope' in m,
                'audit_profile and audit_scope are required together')
        require(m['type'] == 'ARCHITECTURE_REVIEW', 'profile requires ARCHITECTURE_REVIEW')
        enum(m['audit_profile'], {ARCHITECTURE_PROFILE}, 'audit_profile')
        enum(m['audit_scope'], AUDIT_SCOPES, 'audit_scope')
    except ContractError as exc:
        raise ContractError(f'ACOV-REVIEW-PROFILE: {exc}') from exc


def validate_metadata(m, md):
    fields(m, ('id', 'title', 'type', 'status', 'verdict', 'reviewer', 'review_mode', 'created', 'updated', 'target'),
           ('base', 'previous_reviews', 'related_todos', 'tags', 'imported_from', 'blockers', 'cancellation_reason', 'audit_profile', 'audit_scope'))
    id_number('REVIEW', m['id'])
    string(m['title'], 'title')
    require(m['title'].splitlines() == [m['title']], 'title must be single line')
    require(valid_date(m['created']) and valid_date(m['updated']) and m['created'] <= m['updated'], 'invalid created/updated dates or order')
    enum(m['type'], TYPES, 'type')
    validate_architecture_metadata(m)
    enum(m['review_mode'], MODES, 'review_mode')
    imported = m.get('imported_from')
    historical = False
    if 'imported_from' in m:
        fields(imported, ('source', 'original_id', 'original_date'), ('limitations', 'original_status', 'original_verdict'))
        string(imported['source'], 'import source')
        for key in ('original_id', 'original_date'):
            if imported[key] is not None:
                string(imported[key], key)
        for key in ('original_status', 'original_verdict'):
            if key in imported:
                string(imported[key], key)
        limitations = unique_strings(imported.get('limitations', []), 'import limitations')
        if limitations:
            body_section(md, 'Import Limitations')
            historical = True
        if imported['original_id'] is None or imported['original_date'] is None:
            require(historical, 'unknown original provenance requires explicit Import Limitations')
    for key, allowed in (('status', STATUSES), ('verdict', VERDICTS)):
        if not (historical and m[key] is None):
            enum(m[key], allowed, key)
    if m['status'] is not None and m['verdict'] is not None:
        require((m['status'] == 'COMPLETE') == (m['verdict'] != 'NOT_ISSUED'), 'incompatible status/verdict')
    if not (historical and m['reviewer'] is None):
        string(m['reviewer'], 'reviewer')
    target = m['target']
    fields(target, ('repository', 'commit', 'checkout'), ('branch', 'snapshot_evidence'))
    if not (historical and target['repository'] is None):
        string(target['repository'], 'target repository')
    if not (historical and target['commit'] is None):
        sha(target['commit'])
    enum(target['checkout'], {'CLEAN', 'DIRTY'} | ({'UNKNOWN'} if historical else set()), 'checkout')
    for key in ('branch', 'snapshot_evidence'):
        if key in target:
            string(target[key], key)
    require(target['checkout'] != 'DIRTY' or 'snapshot_evidence' in target, 'DIRTY requires snapshot evidence')
    if 'base' in m:
        fields(m['base'], ('commit', 'reason'))
        sha(m['base']['commit'])
        string(m['base']['reason'], 'base reason')
    ids(m.get('previous_reviews', []), 'REVIEW', 'previous_reviews')
    ids(m.get('related_todos', []), 'TODO', 'related_todos')
    unique_strings(m.get('tags', []), 'tags')
    blockers = m.get('blockers', [])
    require(isinstance(blockers, list), 'blockers must be array')
    for item in blockers:
        reason_since(item)
    require(m['status'] != 'BLOCKED' or blockers, 'BLOCKED requires blockers')
    if 'cancellation_reason' in m:
        string(m['cancellation_reason'], 'cancellation_reason')
    require(m['status'] != 'CANCELLED' or 'cancellation_reason' in m, 'CANCELLED requires cancellation_reason')
    return historical


def structured_block(md, heading):
    start, end = md.section(heading.title, heading.level)
    blocks = [b for b in md.fences if start < b.start < end and b.info == 'json']
    require(len(blocks) == 1 and blocks[0].end < end, f'{heading.title}: expected one JSON block')
    block = blocks[0]
    require(not any(l.strip() for l in md.lines[start:block.start - 1]), f'{heading.title}: JSON must immediately follow heading')
    return strict_object(block.content), block.end, end


def finding_labels(md, start, end):
    seen = set()
    for label, number, value, stop in finding_fields(md, start, end):
        require(label not in seen, f'duplicate finding label {label}')
        seen.add(label)
        require(value.strip() or any(line.strip() for n, line in md.prose if number < n < stop)
                or any(number < b.start < stop and b.content.strip() for b in md.fences),
                f'empty finding label {label}')
    for label in FINDING_LABELS:
        require(label in seen, f'missing finding label {label}')


def coverage_table(md, *, strict=False):
    lines = body_section(md, 'Audit Coverage')
    if strict:
        rows = [cells(line) for _, line in lines if line.strip()]
    else:
        rows = [[c.strip() for c in re.split(r'(?<!\\)\|', line.strip().strip('|'))]
                for _, line in lines if line.strip().startswith('|')]
    require(len(rows) >= 3, 'Audit Coverage requires table header, separator and rows')
    require(all(len(row) == 4 and all(row) for row in rows), 'Audit Coverage: expected four nonempty columns')
    require(all(re.fullmatch(r':?-{3,}:?', c) for c in rows[1]), 'Audit Coverage: invalid table separator')
    for row in rows[2:]:
        enum(row[2], COVERAGE, 'Audit Coverage status')
    return rows


def architecture_coverage_table(m, md):
    """Validate declared coverage, not the truth of the audit or its verdict."""
    try:
        rows = coverage_table(md, strict=True)
        require(tuple(rows[0]) == COVERAGE_HEADER, 'Audit Coverage: invalid profile header')
        seen = set()
        for direction, method, status, evidence in rows[2:]:
            require(direction not in seen, f'duplicate direction {direction}')
            seen.add(direction)
            if status in {'NOT_APPLICABLE', 'OUT_OF_SCOPE'}:
                require(meaningful(evidence), f'{direction}: exclusion requires an explicit reason')
            if direction in ARCHITECTURE_DIRECTIONS:
                require(not (m['audit_scope'] == 'FULL' and status == 'OUT_OF_SCOPE'),
                        f'{direction}: FULL cannot exclude mandatory direction')
                require(not (direction in ARCHITECTURE_DIRECTIONS[:2] and
                             status in {'OUT_OF_SCOPE', 'NOT_APPLICABLE'}),
                        f'{direction}: both audit directions are required')
            if m['status'] == 'COMPLETE' and m['verdict'] == 'GREEN':
                require(status not in {'PARTIAL', 'NOT_CHECKED'},
                        f'{direction}: incomplete coverage cannot support GREEN')
        missing = set(ARCHITECTURE_DIRECTIONS) - seen
        require(not missing, 'missing directions: ' + ', '.join(sorted(missing)))
        if m['status'] == 'COMPLETE':
            require(has_section_content(md, *md.section('Mechanism inventory')),
                    'Mechanism inventory: empty section or placeholder')
    except ContractError as exc:
        raise ContractError(f'ACOV-REVIEW-PROFILE: {exc}') from exc


@dataclass
class ReviewInfo:
    findings: dict = field(default_factory=dict)
    triage: dict = field(default_factory=dict)
    reassessment: dict = field(default_factory=dict)
    evidence: list = field(default_factory=list)
    invalidated: bool = False
    incomplete: bool = False

    def disposition(self, fid):
        return self.triage.get(fid, {}).get('disposition', 'PENDING')

    def triage_state(self):
        states = [self.disposition(fid) for fid in self.findings]
        if not states:
            return 'NOT_REQUIRED'
        if all(s == 'PENDING' for s in states):
            return 'NOT_STARTED'
        return 'PARTIAL' if any(s in UNRESOLVED for s in states) else 'COMPLETE'


def parse_review(record, md):
    m = record.metadata
    historical = validate_metadata(m, md)
    info = ReviewInfo(incomplete=historical)
    require(md.unclosed_fence is None, 'unclosed Markdown fence')
    require(not record.archived or m['status'] in ('COMPLETE', 'CANCELLED'), 'only terminal REVIEW may be archived')
    body_section(md, 'Scope')
    body_section(md, 'Governing Contracts')
    if m['status'] == 'COMPLETE':
        body_section(md, 'Assessment')
        body_section(md, 'Limitations')
        require(has_section(md, 'Findings'), 'COMPLETE requires Findings')
    if m['type'] == 'IMPLEMENTATION_ENGINEERING_AUDIT' and (not historical or has_section(md, 'Audit Coverage')):
        coverage_table(md)
    if m.get('audit_profile') == ARCHITECTURE_PROFILE:
        architecture_coverage_table(m, md)
    if 'snapshot_evidence' in m['target']:
        info.evidence.append(('snapshot', m['target']['snapshot_evidence'], False))
    if has_section(md, 'Findings'):
        start, end = md.section('Findings')
        for h in md.headings:
            if h.level != 3 or not start < h.line < end:
                continue
            match = re.fullmatch(r'(F[0-9]+) — (.+)', h.title)
            if historical and not re.match(r'^F[0-9]', h.title):
                continue
            require(match is not None, 'invalid finding heading')
            fid = match[1]
            local_number(fid, 'F')
            require(fid not in info.findings, 'duplicate finding ID')
            data, begin, stop = structured_block(md, h)
            fields(data, ('id', *FINDING_FIELDS, 'acceptance_blocking'))
            require(data['id'] == fid, 'finding heading/JSON ID mismatch')
            for key, allowed in FINDING_FIELDS.items():
                if not (historical and data[key] is None):
                    enum(data[key], allowed, key)
            require(type(data['acceptance_blocking']) is bool or historical and data['acceptance_blocking'] is None, 'acceptance_blocking must be boolean')
            finding_labels(md, begin, stop)
            info.findings[fid] = data
        if not info.findings:
            if historical:
                body_section(md, 'Findings')
            elif m['status'] == 'COMPLETE':
                lines = body_section(md, 'Findings')
                require([line.strip() for _, line in lines if line.strip()] in
                        (['No findings established.'], ['No findings.']),
                        'COMPLETE Findings requires structured findings or explicit no findings')
    if has_section(md, 'Finding Triage'):
        info.triage = md.json_section('Finding Triage')
        for fid, item in info.triage.items():
            require(fid in info.findings, f'{fid}: unknown triage finding')
            fields(item, ('disposition',), ('todos', 'reason', 'evidence'))
            enum(item['disposition'], DISPOSITIONS, 'disposition')
            targets = ids(item.get('todos', []), 'TODO', 'triage todos')
            if item['disposition'] == 'TRACKED':
                require(targets, f'{fid}: TRACKED requires TODOs')
            else:
                require(not targets, f'{fid}: untracked finding has TODO links')
                if item['disposition'] != 'PENDING':
                    string(item.get('reason'), 'triage reason')
            if 'reason' in item:
                string(item['reason'], 'triage reason')
            if item['disposition'] == 'RETRACTED':
                string(item.get('evidence'), 'RETRACTED requires evidence')
                info.evidence.append((fid + ' retraction', item['evidence'], True))
            else:
                require('evidence' not in item, 'triage evidence field is for RETRACTED')
    if has_section(md, 'Previous Findings Reassessment'):
        info.reassessment = md.json_section('Previous Findings Reassessment')
        for ref, item in info.reassessment.items():
            finding_ref(ref)
            fields(item, ('result',), ('finding', 'evidence', 'reason'))
            enum(item['result'], REASSESSMENTS, 'reassessment result')
            if 'finding' in item:
                require(isinstance(item['finding'], str) and item['finding'] in info.findings, 'unknown local reassessment finding')
            if 'reason' in item:
                string(item['reason'], 'reassessment reason')
            if 'evidence' in item:
                string(item['evidence'], 'reassessment evidence')
                info.evidence.append((ref, item['evidence'], True))
            if item['result'] in ('FIXED', 'RETRACTED'):
                require('evidence' in item, 'reassessment requires evidence')
            if item['result'] in ('STILL_PRESENT', 'PARTIALLY_FIXED'):
                require('finding' in item, 'reassessment requires local finding')
            if item['result'] in ('INCONCLUSIVE', 'NOT_CHECKED'):
                require('reason' in item, 'reassessment requires reason')
    if has_section(md, 'Addenda'):
        start, end = md.section('Addenda')
        seen = set()
        for h in md.headings:
            if h.level != 3 or not start < h.line < end or not re.match(r'^A[0-9]', h.title):
                continue
            match = re.fullmatch(r'(A[0-9]+) — (.+)', h.title)
            require(match is not None, 'invalid addendum heading')
            aid = match[1]
            local_number(aid, 'A')
            require(aid not in seen, 'duplicate addendum ID')
            seen.add(aid)
            data, begin, stop = structured_block(md, h)
            fields(data, ('id', 'date', 'author', 'affected', 'effect', 'evidence'))
            require(data['id'] == aid and valid_date(data['date']), 'addendum identity/date mismatch')
            string(data['author'], 'addendum author')
            enum(data['affected'], {'VERDICT'} | set(info.findings), 'addendum affected')
            enum(data['effect'], {'INVALIDATED'}, 'addendum effect')
            string(data['evidence'], 'addendum evidence')
            require(any(l.strip() for n, l in md.prose if begin < n < stop), 'addendum requires rationale')
            info.evidence.append((aid, data['evidence'], True))
            info.invalidated |= data['affected'] == 'VERDICT'
    return info


def ancestors(graph, start):
    seen, todo = set(), list(graph[start])
    while todo:
        node = todo.pop()
        if node not in seen and node in graph:
            seen.add(node)
            todo.extend(graph[node])
    return seen


def check_reviews(store):
    """One authoritative parser and cross-domain checker for both CLI entrypoints."""
    for rid, record in store.reviews.items():
        try:
            md = Markdown(store.read(record.path))
            require(md.metadata() == record.metadata, 'review changed during discovery')
            info = parse_review(record, md)
            store.review_info[rid] = info
            if info.incomplete:
                store.diagnostics.add('WARNING', f'{rid}: imported/incomplete; not new acceptance evidence')
            for tid in record.metadata.get('related_todos', []):
                require(tid in store.records, f'related TODO missing: {tid}')
        except (ValueError, OSError) as exc:
            store.error(rid, exc)
    graph = {rid: store.reviews[rid].metadata.get('previous_reviews', []) for rid in store.review_info}
    for error in graph_errors(graph):
        store.error('previous_reviews', error)
    for rid, info in store.review_info.items():
        try:
            for ref in info.reassessment:
                old, fid = finding_ref(ref)
                require(old != rid and old in ancestors(graph, rid) and fid in store.review_info[old].findings, f'{ref}: not a finding of a prior review')
            for label, raw, allow_finding in info.evidence:
                if allow_finding and FINDING.fullmatch(raw):
                    target, fid = finding_ref(raw)
                    require(target in store.review_info and fid in store.review_info[target].findings, f'{label}: unknown evidence finding {raw}')
                else:
                    store.evidence_path(store.reviews[rid].path, raw)
        except (ValueError, OSError) as exc:
            store.error(rid, exc)
        for fid, item in info.triage.items():
            if item['disposition'] != 'TRACKED':
                continue
            ref = f'{rid}/{fid}'
            for tid in item['todos']:
                task = store.records.get(tid)
                backlinks = task.metadata.get('origin_findings', []) if task else []
                if not isinstance(backlinks, list) or ref not in backlinks:
                    store.error(ref, f'missing reciprocal TODO link: {tid}')
                if task and task.metadata.get('execution') in ('CANCELLED', 'SUPERSEDED'):
                    store.diagnostics.add('WARNING', f'{ref}: tracked {tid} cancelled/superseded; reassess scope')
    paths = {r.path: r.id for r in store.reviews.values()}
    for tid, task in store.records.items():
        try:
            for ref in unique_strings(task.metadata.get('origin_findings', []), 'origin_findings'):
                rid, fid = finding_ref(ref)
                info = store.review_info.get(rid)
                require(info is not None and fid in info.findings and info.disposition(fid) == 'TRACKED' and tid in info.triage[fid]['todos'], f'{ref}: missing reciprocal review triage link')
            gates = task.metadata.get('validation_gates', [])
            require(isinstance(gates, list), 'validation_gates must be array')
            for gate in gates:
                if not isinstance(gate, dict) or not isinstance(gate.get('id'), str):
                    continue
                rid = paths.get(store.gate_targets.get((tid, gate['id'])))
                if not rid or gate.get('result') == 'NOT_APPLICABLE':
                    continue
                info = store.review_info.get(rid)
                require(info is not None, f'{rid}: invalid review for gate')
                meta = store.reviews[rid].metadata
                mapped = {'GREEN': 'PASS', 'RED': 'FAIL', 'INCONCLUSIVE': 'INCONCLUSIVE', 'NOT_ISSUED': 'NOT_RUN'}.get(meta['verdict'])
                require(gate.get('result') == mapped or (mapped is None and gate.get('result') == 'INCONCLUSIVE'), f'{rid}: incompatible review gate result')
                if gate.get('result') == 'PASS' and (info.invalidated or info.incomplete):
                    store.diagnostics.add('WARNING' if task.metadata.get('execution') == 'CLOSED' else 'ERROR', f'{tid}: {rid} invalidated/incomplete review cannot establish new PASS; impact review required')
        except (ValueError, OSError) as exc:
            store.error(tid, exc)


def ordered(store):
    return sorted(store.reviews, key=lambda x: id_number('REVIEW', x))


def inventory_body(store):
    rows = [HEADER.rstrip('\n')]
    for rid in ordered(store):
        record = store.reviews[rid]
        m, info = record.metadata, store.review_info[rid]
        path = quote(record.path.relative_to(store.root).as_posix(), safe='/')
        notes = []
        if info.invalidated:
            notes.append('Invalidated')
        if 'imported_from' in m:
            notes.append('Imported / incomplete' if info.incomplete else 'Imported')
            if info.incomplete:
                notes.append('Structured findings only; original coverage not verified')
        values = [f'[{rid}]({path})', cell(m['title']), m['type'], m['review_mode'], m['status'] or 'UNKNOWN', m['verdict'] or 'UNKNOWN', (m['target']['commit'] or 'UNKNOWN')[:12], str(len(info.findings)), info.triage_state(), '; '.join(notes) or '—']
        rows.append('| ' + ' | '.join(values) + ' |')
    return '\n'.join(rows) + '\n'


def inventory(store, *, stale=True, activate=False):
    try:
        path = store.root / 'REVIEW_INVENTORY.md'
        content = store.read(path, optional=True)
        if content is None and not activate:
            require(not store.reviews, 'missing REVIEW inventory; run reviews.py index')
            store.diagnostics.add('INFO', 'Review Management not activated')
            return None
        original = store.snapshot[path] if content is not None else None
        skeleton = original if original is not None else SKELETON.encode('utf-8')
        if store.diagnostics.exit_code:
            return None
        replacement = replace_generated(skeleton, 'REVIEW', inventory_body(store))
        if stale and original != replacement:
            store.error('REVIEW_INVENTORY.md', 'stale generated inventory; run reviews.py index')
        return original, replacement
    except (ValueError, OSError) as exc:
        store.error('REVIEW_INVENTORY.md', exc)
        return None
