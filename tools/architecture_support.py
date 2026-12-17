"""Read-only P7/1 architecture catalog and typed reference checks.

Only declared views and references are checked, not semantic completeness.
Use the shared Markdown lexer/resolver, never discover code ownership by filename.
"""
from collections import defaultdict, deque
from dataclasses import dataclass
from pathlib import Path
import os
import re
import stat

from common import ContractError
from markdown_support import (Markdown, escaped, link_uses, local_link,
                              local_link_candidate, scan_inline, supported_anchor)

MAP = 'docs/architecture/SYSTEM_MAP.md'
MECHANISM_ID = re.compile(r'[a-z][a-z0-9]*(?:-[a-z0-9]+)*\Z')
ADR_NAME = re.compile(r'ADR-(\d+)-[^/]+\.md\Z')
DESIGN = {'Draft', 'Accepted', 'Superseded', 'Deprecated'}
FIELDS = {'Design': DESIGN, 'Implementation': {'Planned', 'Partial', 'Implemented'},
          'Verification': {'Not tested', 'Partial', 'Failed', 'Verified'}}
MAP_HEADER = ('ID', 'Mechanism / aliases', 'Owner / boundary', 'Implementation', 'L2')
RETIRED_HEADER = ('ID', 'Reason', 'Historical record', 'Replacement')
REF_HEADER = ('Role', 'Reference')
ROLES = ('Specification', 'Source', 'Tests', 'Evidence', 'ADR')
L2_SECTIONS = ('Purpose and capabilities', 'Owner and boundaries', 'Interfaces',
               'Reuse / extension points', 'Architecture references')


@dataclass(frozen=True)
class Mechanism:
    id: str
    path: Path
    line: int
    implementation: str = ''
    replacement: str = ''


def adr_id(value):
    """Canonical positive numeric ADR identity (same normalization in both CLIs)."""
    match = re.fullmatch(r'ADR-([0-9]+)', value) if isinstance(value, str) else None
    if not match or int(match[1]) <= 0 or value != f'ADR-{int(match[1]):03d}':
        raise ContractError(f'noncanonical ADR ID {value!r}')
    return value


def adr_path_id(path):
    match = ADR_NAME.fullmatch(path.name)
    if not match:
        raise ContractError(f'{path.name}: expected ADR-NNN-topic.md')
    return adr_id('ADR-' + match[1])


def adr_status(md):
    values = [m[1] for _, line in md.visible
              if (m := re.fullmatch(r'- Status:\s*(.*?)\s*', line))]
    if len(values) != 1 or values[0] not in DESIGN:
        raise ContractError('missing/invalid ADR Status')
    return values[0]


def mechanism_rows(md):
    """Read the canonical tables; optional retirement table is not a second registry."""
    start, end = md.section('Mechanisms')
    for number, row in table(md, start, end, MAP_HEADER):
        yield False, number, row
    if any(h.level == 2 and h.title == 'Retired mechanisms' for h in md.headings):
        start, end = md.section('Retired mechanisms')
        for number, row in table(md, start, end, RETIRED_HEADER):
            yield True, number, row


def meaningful(value):
    """Reject empty and obvious placeholders, not engineering prose by heuristic."""
    value = value.strip()
    return bool(value and value.casefold() not in {'-', '—', 'tbd', 'todo', 'n/a', 'none', '?', '...'}
                and not (value.startswith('<') and value.endswith('>')))


def has_section_content(md, start, end, *, include_inline=True):
    """Check for rendered prose, list content or links within section bounds."""
    excluded = {heading.line for heading in md.headings}
    excluded.update(number for number, _, _ in md.reference_definitions())
    lines = md.prose if include_inline else md.visible
    return any(start < number < end and number not in excluded
               and meaningful(re.sub(r'^\s*(?:(?:[-+*]|[0-9]+[.)])\s+)+', '', line))
               for number, line in lines)


def cells(line):
    line = line.strip()
    if not line.startswith('|') or not line.endswith('|') or escaped(line, len(line) - 1):
        raise ContractError('expected leading/trailing table pipe')
    offsets = [i for i, char in enumerate(line) if char == '|' and not escaped(line, i)]
    return tuple(line[a + 1:b].strip() for a, b in zip(offsets, offsets[1:]))


def table(md, start, end, header):
    """One exact, contiguous table; rows remain associated with source lines."""
    # A missing outer pipe must not make a malformed row disappear. Ignore
    # pipes that exist only in inline code or comments for row discovery.
    candidates = {n for n, line in md.visible if start < n < end and
                  any(char == '|' and not escaped(line, i) for i, char in enumerate(line))}
    rows = [(n, line) for n, line in md.prose if n in candidates]
    if len(rows) < 2 or cells(rows[0][1]) != header:
        raise ContractError('expected one table with header ' + ' | '.join(header))
    sep = cells(rows[1][1])
    if len(sep) != len(header) or any(not re.fullmatch(r':?---+:?', item) for item in sep):
        raise ContractError('invalid table separator')
    for (prev, _), (current, _) in zip(rows, rows[1:]):
        if current != prev + 1:
            raise ContractError('multiple or noncontiguous tables')
    for number, line in rows[2:]:
        row = cells(line)
        if len(row) != len(header) or row == header:
            raise ContractError(f'line {number}: invalid row shape')
        yield number, row


def single_link_parts(md, value):
    definitions = {}
    for _, key, raw in md.reference_definitions():
        definitions.setdefault(key, raw)
    uses = list(link_uses(value, scan_inline(value, allow_definition=False), definitions))
    if len(uses) != 1 or uses[0][0:2] != (0, len(value)) or not uses[0][2].strip():
        raise ContractError('expected exactly one local Markdown link')
    return uses[0][2], uses[0][3]


def single_link(md, value):
    return single_link_parts(md, value)[1]


def section_end(md, heading):
    return next((h.line for h in md.headings if h.line > heading.line and h.level <= heading.level),
                len(md.lines) + 1)


def l2_headings(md):
    return [h for h in md.headings if h.level == 2 and re.match(r'^L2(?:\s|$)', h.title)]


def status_fields(md, start, end):
    result = defaultdict(list)
    for n, line in md.visible:
        if start < n < end:
            field = re.fullmatch(r'- (Design|Implementation|Verification|Scope):\s*(.*?)\s*', line)
            if field:
                result[field[1]].append(field[2])
    return result


def sentinel(value):
    m = re.fullmatch(r'(None|N/A):\s*(.*)', value)
    if m:
        if not meaningful(m[2]):
            raise ContractError('sentinel requires a concrete reason')
        return m[1]
    return None


class ArchitectureCatalog:
    def __init__(self, root, parsed, diagnostics):
        self.root, self.parsed, self.diagnostics = root, parsed, diagnostics
        self.active = {}
        self.retired = {}
        self.views = defaultdict(list)
        self.l3_targets = set()
        self.map_complete = False
        self.extra_markdown = {}

    def emit(self, code, path, line, message, level='ERROR'):
        self.diagnostics.add(level, f'{code} {path.relative_to(self.root)}:{line}: {message}',
                             incomplete=level == 'SKIPPED')

    def resolve(self, path, md, value, number, code, *, markdown=False, scanned=False):
        """Resolve one strict managed reference, preserving unavailable vs missing."""
        try:
            raw = single_link(md, value)
            target, anchor = local_link(self.root, path, raw, reject_symlinks=True, directory_index=False)
            if target is None:
                raise ContractError('required reference must be local')
            if markdown and target.suffix.lower() != '.md':
                raise ContractError('expected Markdown document')
            if scanned and not target.is_relative_to(self.root / 'docs'):
                raise ContractError('expected document under docs/')
            if target.suffix.lower() == '.md' and (markdown or anchor or scanned):
                if not supported_anchor(anchor) and anchor:
                    self.emit('ACOV-UNAVAILABLE', path, number, f'{value}: unsupported required anchor', 'SKIPPED')
                    return None
                tmd = self.parsed.get(target)
                if tmd is None:
                    if scanned or target.is_relative_to(self.root / 'docs'):
                        self.emit('ACOV-UNAVAILABLE', path, number, f'{value}: target not parsed', 'SKIPPED')
                        return None
                    tmd = self.extra_markdown.get(target)
                    if tmd is None:
                        tmd = Markdown(target.read_text(encoding='utf-8'))
                        self.extra_markdown[target] = tmd
                if anchor and anchor not in tmd.anchors():
                    raise ContractError('missing heading anchor')
            return target, anchor
        except OSError as exc:
            self.emit('ACOV-UNAVAILABLE', path, number, f'{value}: {exc}', 'SKIPPED')
        except ValueError as exc:
            self.emit(code, path, number, f'{value}: {exc}')
        return None

    def unique(self, mid, path, line):
        if mid in self.active or mid in self.retired:
            self.emit('ACOV-ID-DUP', path, line, f'duplicate mechanism ID {mid}')
            return False
        return True

    def read_map(self):
        path = self.root / MAP
        md = self.parsed.get(path)
        if md is None:
            # Missing/invalid entry is already diagnosed by docs; do not infer orphans.
            if path.exists():
                self.emit('ACOV-UNAVAILABLE', path, 1, 'SYSTEM_MAP not parsed', 'SKIPPED')
            else:
                self.emit('ACOV-MAP-SCHEMA', path, 1, 'missing SYSTEM_MAP')
            return
        try:
            start, end = md.section('Mechanisms')
            rows = list(table(md, start, end, MAP_HEADER))
        except ContractError as exc:
            self.emit('ACOV-MAP-SCHEMA', path, 1, str(exc))
            return
        self.map_complete = True
        for number, (mid, name, owner, implementation, ref) in rows:
            if not MECHANISM_ID.fullmatch(mid):
                self.emit('ACOV-MAP-SCHEMA', path, number, f'invalid mechanism ID {mid!r}')
                self.map_complete = False
                continue
            if not self.unique(mid, path, number):
                continue
            self.active[mid] = Mechanism(mid, path, number, implementation)
            if not meaningful(name) or not meaningful(owner) or implementation not in FIELDS['Implementation']:
                self.emit('ACOV-MAP-SCHEMA', path, number, f'{mid}: invalid name, owner or Implementation')
            resolved = self.resolve(path, md, ref, number, 'ACOV-L2-MISSING', markdown=True, scanned=True)
            if resolved is None:
                continue
            target, anchor = resolved
            tmd = self.parsed[target]
            matches = [h for h, slug in tmd.heading_anchors()
                       if h.level == 2 and h.title == f'L2 {mid}' and slug == anchor == f'l2-{mid}']
            if len(matches) != 1:
                self.emit('ACOV-L2-MISSING', path, number, f'{mid}: expected exact L2 heading/anchor in {target.relative_to(self.root)}')
                continue
            self.views[mid].append((target, matches[0].line, number))
        self.read_retired(path, md)

    def read_retired(self, path, md):
        if not any(h.level == 2 and h.title == 'Retired mechanisms' for h in md.headings):
            return
        try:
            start, end = md.section('Retired mechanisms')
            rows = list(table(md, start, end, RETIRED_HEADER))
        except ContractError as exc:
            self.emit('ACOV-RETIRED', path, 1, str(exc))
            return
        for number, (mid, reason, ref, replacement) in rows:
            if not MECHANISM_ID.fullmatch(mid) or not meaningful(reason):
                self.emit('ACOV-RETIRED', path, number, 'invalid retirement ID/reason')
                continue
            if not self.unique(mid, path, number):
                self.emit('ACOV-RETIRED', path, number, f'reused ID {mid}')
                continue
            self.resolve(path, md, ref, number, 'ACOV-RETIRED', markdown=True)
            successor = ''
            try:
                if sentinel(replacement) != 'N/A':
                    if not MECHANISM_ID.fullmatch(replacement):
                        raise ContractError('invalid replacement ID')
                    successor = replacement
            except ContractError as exc:
                self.emit('ACOV-RETIRED', path, number, str(exc))
            self.retired[mid] = Mechanism(mid, path, number, replacement=successor)
        for mid, record in self.retired.items():
            next_id = record.replacement
            if next_id and next_id not in self.active and next_id not in self.retired:
                self.emit('ACOV-RETIRED', path, record.line, f'{mid}: unknown replacement {next_id}')
        # Iterate chains with per-chain sets, without recursive depth limits.
        checked = set()
        for mid in self.retired:
            chain = set()
            current = mid
            while current in self.retired and current not in checked:
                if current in chain:
                    self.emit('ACOV-RETIRED', path, self.retired[current].line, f'{current}: replacement cycle')
                    break
                chain.add(current)
                current = self.retired[current].replacement
            checked.update(chain)

    def check_view(self, path, md, heading):
        mid = heading.title[3:]
        if not heading.title.startswith('L2 ') or not MECHANISM_ID.fullmatch(mid):
            self.emit('ACOV-L2-SCHEMA', path, heading.line, 'invalid L2 mechanism ID')
            return
        end = section_end(md, heading)
        subsections = [h for h in md.headings if heading.line < h.line < end and h.level == 3]
        fields = status_fields(md, heading.line, subsections[0].line if subsections else end)
        values = {}
        for field in (*FIELDS, 'Scope'):
            vs = fields[field]
            if len(vs) != 1 or (not meaningful(vs[0]) if field == 'Scope' else vs[0] not in FIELDS[field]):
                self.emit('ACOV-L2-SCHEMA', path, heading.line, f'{mid}: missing/invalid {field}')
            else:
                values[field] = vs[0]
        # Reject a second metadata field hidden after the first subsection.
        all_fields = status_fields(md, heading.line, end)
        for field in (*FIELDS, 'Scope'):
            if len(all_fields[field]) != len(fields[field]):
                self.emit('ACOV-L2-SCHEMA', path, heading.line, f'{mid}: misplaced {field}')
        implementation, verification = values.get('Implementation'), values.get('Verification')
        record = self.active.get(mid)
        if record and implementation and implementation != record.implementation:
            self.emit('ACOV-STATUS', path, heading.line, f'{mid}: Implementation differs from L1')
        if implementation == 'Planned' and verification and verification != 'Not tested':
            self.emit('ACOV-STATUS', path, heading.line, f'{mid}: Planned requires Not tested')
        wanted = (*L2_SECTIONS, 'Implementation scope') if implementation == 'Partial' else L2_SECTIONS
        for title in wanted:
            matches = [h for h in subsections if h.title == title]
            if len(matches) != 1:
                self.emit('ACOV-L2-SCHEMA', path, heading.line, f'{mid}: expected one ### {title}')
                continue
            section = matches[0]
            stop = min(end, section_end(md, section))
            if title == 'Architecture references':
                self.check_refs(path, md, section.line, stop, mid, implementation, verification)
            elif not has_section_content(md, section.line, stop):
                self.emit('ACOV-L2-SCHEMA', path, section.line, f'{mid}: empty {title}')

    def check_refs(self, path, md, start, end, mid, implementation, verification):
        try:
            rows = list(table(md, start, end, REF_HEADER))
        except ContractError as exc:
            self.emit('ACOV-L2-SCHEMA', path, start, f'{mid}: {exc}')
            return
        entries = defaultdict(list)
        seen = set()
        for number, (role, value) in rows:
            if role not in ROLES:
                self.emit('ACOV-REF', path, number, f'{mid}: unknown reference role {role}')
                continue
            try:
                absent = sentinel(value)
            except ContractError as exc:
                self.emit('ACOV-REF', path, number, f'{mid} {role}: {exc}')
                continue
            if absent:
                entries[role].append(absent)
                continue
            # Distinguish invalid/unavailable links from a declared absence.
            entries[role].append('link')
            target = self.resolve(path, md, value, number, 'ACOV-REF',
                                  markdown=role in {'Specification', 'Evidence', 'ADR'},
                                  scanned=role in {'Specification', 'ADR'})
            if target is None:
                continue
            file, anchor = target
            key = (role, file, anchor)
            if key in seen:
                self.emit('ACOV-REF', path, number, f'{mid}: duplicate {role} reference {value}')
            seen.add(key)
            if file.name == 'README.md':
                self.emit('ACOV-REF', path, number, f'{mid} {role}: index is not a typed artifact')
            if role == 'ADR' and (file.parent != self.root / 'docs/adr' or not ADR_NAME.fullmatch(file.name)):
                self.emit('ACOV-REF', path, number, f'{mid}: noncanonical ADR reference')
            if role == 'ADR' and file.parent == self.root / 'docs/adr' and ADR_NAME.fullmatch(file.name):
                try:
                    adr_path_id(file)
                except ContractError as exc:
                    self.emit('ACOV-REF', path, number, f'{mid}: {exc}')
            if role == 'Specification':
                self.l3_targets.add(file)
                tmd = self.parsed[file]
                target_heading = next((h for h, slug in tmd.heading_anchors() if slug == anchor), None)
                # A combined document must actually point outside the overview.
                if (file == path or l2_headings(tmd)) and (not target_heading or target_heading.level == 1 or
                        any(h.line <= target_heading.line < section_end(tmd, h) for h in l2_headings(tmd))):
                    self.emit('ACOV-REF', path, number, f'{mid}: Specification must target a distinct L3 section')
        for role in ROLES:
            kinds = entries[role]
            if not kinds:
                self.emit('ACOV-REF', path, start, f'{mid}: missing {role} reference')
                continue
            if len(kinds) > 1 and any(k != 'link' for k in kinds):
                self.emit('ACOV-REF', path, start, f'{mid}: {role} mixes links/sentinels or repeats sentinel')
            if role == 'Specification' and kinds != ['link'] * len(kinds):
                self.emit('ACOV-REF', path, start, f'{mid}: Specification requires local contract')
            if role == 'Source':
                if implementation in {'Partial', 'Implemented'} and any(k != 'link' for k in kinds):
                    self.emit('ACOV-REF', path, start, f'{mid}: {implementation} requires Source link')
                if implementation == 'Planned' and 'link' in kinds:
                    self.emit('ACOV-REF', path, start, f'{mid}: Planned Source must declare absence or N/A')
            if role == 'Evidence' and ('N/A' in kinds or
                    verification in {'Partial', 'Failed', 'Verified'} and 'None' in kinds):
                self.emit('ACOV-REF', path, start, f'{mid}: Evidence required for verification status')
            if role == 'Tests' and 'None' in kinds:
                if verification == 'Verified':
                    self.emit('ACOV-REF', path, start, f'{mid}: Verified requires Tests or justified N/A')
                elif implementation in {'Partial', 'Implemented'}:
                    self.emit('ACOV-TEST-GAP', path, start, f'{mid}: Tests not declared', 'WARNING')
            if role == 'ADR' and 'None' in kinds:
                self.emit('ACOV-REF', path, start, f'{mid}: ADR requires link or justified N/A')

    def check_all(self):
        self.read_map()
        declarations = defaultdict(list)
        docs = [(path, md) for path, md in self.parsed.items() if path.is_relative_to(self.root / 'docs')]
        for path, md in docs:
            for heading in l2_headings(md):
                mid = heading.title[3:]
                declarations[mid].append((path, heading.line))
                self.check_view(path, md, heading)
                if self.map_complete and mid not in self.active:
                    self.emit('ACOV-L2-ORPHAN', path, heading.line, f'{mid}: no active SYSTEM_MAP row')
                elif mid in self.active and self.views[mid] and (path, heading.line) not in [v[:2] for v in self.views[mid]]:
                    self.emit('ACOV-L2-ORPHAN', path, heading.line, f'{mid}: L1 does not point to this L2')
        for mid, views in declarations.items():
            if len(views) > 1:
                path, line = views[1]
                self.emit('ACOV-ID-DUP', path, line, f'duplicate L2 declaration {mid}')
        for path, md in docs:
            if path.name == 'README.md':
                continue
            rel = path.relative_to(self.root).as_posix()
            component = any(rel.startswith(f'docs/architecture/{kind}/') for kind in ('systems', 'specifications', 'contracts'))
            if not component and path not in self.l3_targets:
                continue
            views = l2_headings(md)
            if rel.startswith('docs/architecture/systems/') and not views and path not in self.l3_targets:
                self.emit('ACOV-L2-SCHEMA', path, 1, 'system card requires addressable L2 section')
                continue
            spans = [(h.line, section_end(md, h)) for h in views]
            fields = defaultdict(list)
            for n, line in md.visible:
                if any(a <= n < b for a, b in spans):
                    continue
                m = re.fullmatch(r'- (Design|Implementation|Verification):\s*(.*?)\s*', line)
                if m:
                    fields[m[1]].append(m[2])
            # Single combined scope can use its L2 metadata; standalone and
            # multiple views with independent L3 require document-level metadata.
            has_l3 = path in self.l3_targets or any(h.level == 2 and h.title.startswith('L3 ') for h in md.headings)
            if not views or (len(views) > 1 and has_l3) or fields:
                for field, allowed in FIELDS.items():
                    if len(fields[field]) != 1 or fields[field][0] not in allowed:
                        self.emit('ACOV-L2-SCHEMA', path, 1, f'missing/invalid {field} (document-level contract)')
        return self


def inspect_architecture(root, parsed, diagnostics):
    return ArchitectureCatalog(root, parsed, diagnostics).check_all()


# P7/1 independent mandatory minimum: never derive it from the documents
# being checked. Project extensions cannot subtract these requirements.
DEVELOPMENT = 'docs/development/'
DEV_NAMES = ('DOCUMENTATION', 'WORKFLOW', 'PLAYBOOK', 'TOOLING',
             'TODO_MANAGEMENT_POLICY', 'REVIEWER', 'REVIEW_MANAGEMENT_POLICY',
             'EVIDENCE_POLICY', 'BUILD', 'TESTING', 'PERFORMANCE')
DEV_DOCS = tuple(DEVELOPMENT + name + '.md' for name in DEV_NAMES)
DEV_INDEX = DEVELOPMENT + 'README.md'
PLAYBOOK = DEVELOPMENT + 'PLAYBOOK.md'
ARCH_INDEXES = tuple('docs/architecture/' + kind + '/README.md'
                     for kind in ('systems', 'specifications', 'contracts'))
DOC_INDEX_TARGETS = ('docs/ARCHITECTURE.md', 'docs/REQUIREMENTS.md', 'docs/GLOSSARY.md',
                     MAP, *ARCH_INDEXES, 'docs/adr/README.md',
                     'docs/requirements/README.md', 'docs/formats/README.md',
                     'docs/references/README.md', DEV_INDEX)
REQUIRED_NORMS = ('AGENTS.md', 'PROGRESS.md', 'ROADMAP.md', 'TODO_INVENTORY.md',
                  'docs/README.md', *DOC_INDEX_TARGETS, *DEV_DOCS)
L0_DIRECT = ('PROGRESS.md', 'ROADMAP.md', 'TODO_INVENTORY.md', 'docs/README.md', MAP,
             *(DEVELOPMENT + name + '.md' for name in DEV_NAMES[:8]))
WF_SECTIONS = ('Trigger', 'Required reading', 'Preconditions', 'Permissions',
               'Procedure', 'Checkpoints', 'Result', 'Exceptions')
_WF_TARGETS = {
    'D': DEVELOPMENT + 'DOCUMENTATION.md', 'W': DEVELOPMENT + 'WORKFLOW.md',
    'T': DEVELOPMENT + 'TODO_MANAGEMENT_POLICY.md', 'R': DEVELOPMENT + 'REVIEW_MANAGEMENT_POLICY.md',
    'V': DEVELOPMENT + 'REVIEWER.md', 'E': DEVELOPMENT + 'EVIDENCE_POLICY.md',
    'O': DEVELOPMENT + 'TOOLING.md', 'X': DEVELOPMENT + 'TESTING.md',
    'M': MAP, 'I': 'docs/README.md', 'A': 'AGENTS.md', 'P': 'PROGRESS.md', 'S': 'ROADMAP.md',
}
WF_READING = {
    f'WF-{n:02d}': tuple(_WF_TARGETS[k] for k in keys)
    for n, keys in enumerate(('DISM', 'WTRE', 'MDW', 'MDWT', 'TMD', 'TWD',
                              'TWMD', 'TWEDX', 'EOX', 'VRED', 'VRE', 'RVE',
                              'RE', 'RT', 'VR', 'TW', 'TR', 'ATR', 'WOP', 'EO',
                              'DWVRME'), 1)
}


class NormativeCoverage:
    """Strict confirmed L0 routes, index membership and workflow schemas.

    The normal multi-root graph remains a separate compatibility check.
    Only actual local Markdown link uses are edges; unknown reachability is
    not absence. No external URL, directory fallback or symlink is a route.
    """
    def __init__(self, root, parsed, diagnostics, unreadable, catalog):
        self.root, self.diagnostics, self.catalog = root, diagnostics, catalog
        self.parsed = dict(parsed)
        self.unreadable = set(unreadable)
        self.invalid = set()
        self.missing = set()
        self.route_cache = {}

    def emit(self, code, source, line, message, level='ERROR'):
        self.diagnostics.add(level, f'{code} {source.relative_to(self.root)}:{line}: {message}',
                             incomplete=level == 'SKIPPED')

    def load(self, path):
        """Lazy read of linked Markdown outside the legacy scan, without writes."""
        if path in self.parsed:
            return self.parsed[path]
        if path in self.unreadable or path in self.invalid or path in self.missing:
            return None
        try:
            if any(p.is_symlink() for p in (path, *path.parents) if p.is_relative_to(self.root)):
                raise ContractError('symlink is not a managed path')
            if not stat.S_ISREG(path.stat().st_mode):
                raise ContractError('expected regular file')
            self.parsed[path] = Markdown(path.read_text(encoding='utf-8'))
            return self.parsed[path]
        except (FileNotFoundError, NotADirectoryError):
            self.missing.add(path)
        except OSError:
            self.unreadable.add(path)
        except ValueError:
            self.invalid.add(path)
        return None

    def require_file(self, path):
        if self.load(path) is None:
            if path in self.unreadable:
                self.emit('ACOV-UNAVAILABLE', path, 1, 'mandatory normative document unreadable', 'SKIPPED')
            else:
                self.emit('ACOV-NORM-MISSING', path, 1, 'mandatory normative document absent or invalid')
            return False
        return True

    def resolve(self, source, raw):
        """Return (target, anchor, confirmed); None target = not a route.

        Raises OSError only when the target itself cannot be resolved. A
        known unreadable target/unsupported anchor is a tentative route.
        """
        target, anchor = local_link(self.root, source, raw, reject_symlinks=True, directory_index=False)
        if target is None or target.suffix.lower() != '.md':
            return None, '', False
        md = self.load(target)
        if md is None:
            if target in self.unreadable:
                return target, anchor, False
            raise ContractError('invalid Markdown target')
        if anchor:
            if not supported_anchor(anchor):
                return target, anchor, False
            if anchor not in md.anchors():
                raise ContractError('missing heading anchor')
        return target, anchor, True

    def routes(self, source, bounds=None, *, allowed_entries=None):
        """Confirmed and tentative target sets plus unresolvable IO flag."""
        key = (source, bounds, allowed_entries)
        if key in self.route_cache:
            return self.route_cache[key]
        md = self.load(source)
        confirmed, tentative = set(), set()
        unknown = source in self.unreadable
        if md is not None:
            for line, raw in md.link_uses():
                if bounds and not bounds[0] < line < bounds[1]:
                    continue
                try:
                    target, anchor, valid = self.resolve(source, raw)
                    if target is not None and (allowed_entries is None or (target, anchor) in allowed_entries):
                        (confirmed if valid else tentative).add(target)
                except OSError:
                    # No symlink/fallback can be a valid mandatory route. The
                    # decoded lexical candidate therefore identifies exactly
                    # which target could be unavailable, not every direct link.
                    try:
                        candidate, anchor = local_link_candidate(source, raw)
                        if candidate is not None:
                            candidate = Path(os.path.abspath(candidate))
                            if (candidate.is_relative_to(self.root) and candidate.suffix.lower() == '.md'
                                    and (allowed_entries is None or (candidate, anchor) in allowed_entries)):
                                tentative.add(candidate)
                    except ValueError:
                        continue
                except ValueError:
                    # Invalid links are not traversable. Legacy link checks
                    # diagnose ordinary links; mandatory membership below
                    # diagnoses a missing valid route independently.
                    continue
        result = confirmed, tentative, unknown
        self.route_cache[key] = result
        return result

    def require_routes(self, source, targets, code, bounds=None, context='', *, allowed_entries=None):
        if self.load(source) is None:
            return  # require_file or scan already diagnosed the source
        confirmed, tentative, unknown = self.routes(source, bounds, allowed_entries=allowed_entries)
        for target in sorted(set(targets) - confirmed):
            message = f'{context}required link to {target.relative_to(self.root)}'
            if target in tentative or unknown:
                self.emit('ACOV-UNAVAILABLE', source, bounds[0] if bounds else 1,
                          message + ' cannot be confirmed', 'SKIPPED')
            else:
                self.emit(code, source, bounds[0] if bounds else 1, message + ' missing or invalid')

    def project_routes(self, agents):
        md = self.load(agents)
        if md is None:
            return set()
        targets = set()
        try:
            start, end = md.section('Project normative routes')
            for number, (scope, value) in table(md, start, end, ('Scope', 'Required document')):
                try:
                    if not meaningful(scope):
                        raise ContractError('project normative scope is required')
                    target, _, valid = self.resolve(agents, single_link(md, value))
                    if target is None:
                        raise ContractError('required project route must be local Markdown')
                    targets.add(target)
                    if not valid:
                        self.emit('ACOV-UNAVAILABLE', agents, number,
                                  f'{value}: required project route unavailable', 'SKIPPED')
                except OSError as exc:
                    self.emit('ACOV-UNAVAILABLE', agents, number, str(exc), 'SKIPPED')
                except ValueError as exc:
                    self.emit('ACOV-L0-ROUTE', agents, number, str(exc))
        except ContractError as exc:
            self.emit('ACOV-L0-ROUTE', agents, 1, str(exc))
        return targets

    def walk_routes(self, agents, *, include_tentative=False):
        queue, visited, unreadable_source = deque([agents]), set(), False
        while queue:
            source = queue.popleft()
            if source in visited:
                continue
            visited.add(source)
            confirmed, tentative, unknown = self.routes(source)
            targets = confirmed | tentative if include_tentative else confirmed
            queue.extend(sorted(targets - visited))
            unreadable_source |= unknown
        return visited, unreadable_source

    def check_reachability(self, agents, required):
        if self.load(agents) is None:
            return
        confirmed, _ = self.walk_routes(agents)
        unresolved = required - confirmed - self.missing - self.invalid
        if not unresolved:
            return
        # A tentative edge can matter only if it can extend the confirmed
        # graph or expose an unreadable source with unknown outgoing links.
        possible, unreadable_source = self.walk_routes(agents, include_tentative=True)
        for path in sorted(unresolved):
            if path in possible or unreadable_source:
                self.emit('ACOV-UNAVAILABLE', agents, 1,
                          f'L0 reachability of {path.relative_to(self.root)} unknown', 'SKIPPED')
            else:
                self.emit('ACOV-L0-ROUTE', agents, 1,
                          f'{path.relative_to(self.root)} unreachable from AGENTS.md')

    def check_indexes(self):
        for source, names in (('docs/README.md', DOC_INDEX_TARGETS),
                              (DEV_INDEX, DEV_DOCS), (MAP, ARCH_INDEXES)):
            self.require_routes(self.root / source, [self.root / n for n in names], 'ACOV-INDEX')
        # Index a file once, including combined L2/L3; logical views outside
        # these directories are addressed from L1/L2, not relocated.
        for index_name in (*ARCH_INDEXES, 'docs/adr/README.md'):
            index = self.root / index_name
            targets = []
            for path, md in self.parsed.items():
                if path == index or path.name == 'README.md' or not path.is_relative_to(index.parent):
                    continue
                if index_name == 'docs/adr/README.md':
                    include = bool(ADR_NAME.fullmatch(path.name))
                else:
                    include = (bool(l2_headings(md)) or path in self.catalog.l3_targets
                               or any(h.level == 2 and h.title.startswith('L3 ') for h in md.headings)
                               or index_name != ARCH_INDEXES[0])
                if include:
                    targets.append(path)
            self.require_routes(index, targets, 'ACOV-INDEX')

    def check_workflows(self):
        source = self.root / PLAYBOOK
        md = self.load(source)
        if md is None:
            return
        declared = defaultdict(list)
        anchors = {h.line: slug for h, slug in md.heading_anchors()}
        for heading in md.headings:
            if heading.level != 2 or not heading.title.startswith('WF-'):
                continue
            match = re.fullmatch(r'(WF-([0-9]{2,})) (\S.*)', heading.title)
            if not match or int(match[2]) < 1 or match[1] != f'WF-{int(match[2]):02d}':
                self.emit('ACOV-WF-SCHEMA', source, heading.line, 'invalid workflow heading/ID')
                continue
            declared[match[1]].append(heading)
        selected = defaultdict(list)
        try:
            start, end = md.section('Выбор сценария')
            for number, (trigger, value) in table(md, start, end, ('Запрос / ситуация', 'Сценарий')):
                try:
                    label, raw = single_link_parts(md, value)
                    if not meaningful(trigger) or not re.fullmatch(r'WF-[0-9]{2,}', label):
                        raise ContractError('expected trigger and WF-ID link label')
                    selected[label].append(number)
                    target, anchor, valid = self.resolve(source, raw)
                    if target != source or not anchor:
                        raise ContractError(f'{label}: selection must link to its local workflow heading')
                    if not valid:
                        self.emit('ACOV-UNAVAILABLE', source, number, f'{label}: anchor not confirmed', 'SKIPPED')
                    elif len(declared[label]) != 1 or anchor != anchors.get(declared[label][0].line):
                        raise ContractError(f'{label}: wrong workflow selection anchor')
                except OSError as exc:
                    self.emit('ACOV-UNAVAILABLE', source, number, str(exc), 'SKIPPED')
                except ValueError as exc:
                    self.emit('ACOV-WF-SCHEMA', source, number, str(exc))
        except ContractError as exc:
            self.emit('ACOV-WF-SCHEMA', source, 1, str(exc))
        for wid in sorted(set(WF_READING) | set(declared) | set(selected)):
            heads = declared[wid]
            rows = selected[wid]
            if not heads or not rows:
                self.emit('ACOV-WF-MISSING', source, 1, f'{wid}: missing workflow section or selection row')
            if len(heads) > 1 or len(rows) > 1:
                self.emit('ACOV-WF-DUP', source, 1, f'{wid}: duplicate workflow section or selection row')
            for head in heads:
                end = section_end(md, head)
                for name in WF_SECTIONS:
                    sections = [h for h in md.headings if head.line < h.line < end and h.level == 3 and h.title == name]
                    if len(sections) != 1:
                        self.emit('ACOV-WF-SCHEMA', source, head.line, f'{wid}: expected one {name} subsection')
                        continue
                    sub = sections[0]
                    bounds = (sub.line, section_end(md, sub))
                    if not has_section_content(md, *bounds, include_inline=False):
                        self.emit('ACOV-WF-SCHEMA', source, sub.line, f'{wid}: empty {name}')
                    if name == 'Required reading':
                        targets = [self.root / n for n in WF_READING.get(wid, ())]
                        self.require_routes(source, targets, 'ACOV-WF-SCHEMA', bounds, wid + ': ')
                        confirmed, tentative, unknown = self.routes(source, bounds)
                        if not targets and not confirmed:
                            self.emit('ACOV-UNAVAILABLE' if tentative or unknown else 'ACOV-WF-SCHEMA',
                                      source, sub.line, f'{wid}: no confirmed local reading link',
                                      'SKIPPED' if tentative or unknown else 'ERROR')

    def check_all(self):
        agents = self.root / 'AGENTS.md'
        required = {self.root / n for n in REQUIRED_NORMS}
        review_index = self.root / 'REVIEW_INVENTORY.md'
        # Same activation boundary as review management: inventory or records.
        if (review_index in self.parsed or review_index in self.unreadable or review_index.exists()
                or any(p.name == 'REVIEW.md' and p.is_relative_to(self.root / 'reviews')
                       for p in set(self.parsed) | self.unreadable)):
            required.add(review_index)
        for path in sorted(required):
            self.require_file(path)
        project_documents = self.project_routes(agents)
        required.update(project_documents)
        playbook = self.root / PLAYBOOK
        self.require_routes(agents, [self.root / n for n in L0_DIRECT if n != PLAYBOOK], 'ACOV-L0-ROUTE')
        playbook_md = self.load(playbook)
        allowed_entries = None
        if playbook_md is not None:
            anchors = {anchor for heading, anchor in playbook_md.heading_anchors()
                       if heading.level == 2 and heading.title == 'Выбор сценария'}
            allowed_entries = frozenset((playbook, anchor) for anchor in anchors | {''})
        # Without readable headings, resolve the link as tentative instead of
        # rejecting an anchor whose destination cannot be checked.
        self.require_routes(agents, [playbook], 'ACOV-L0-ROUTE',
                            context='workflow selection: ', allowed_entries=allowed_entries)
        self.check_reachability(agents, required)
        self.check_indexes()
        self.check_workflows()
        return {path: self.parsed[path] for path in project_documents if path in self.parsed}


def inspect_normative_routes(root, parsed, diagnostics, unreadable, catalog):
    return NormativeCoverage(root, parsed, diagnostics, unreadable, catalog).check_all()
