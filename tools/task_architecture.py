"""P7.3 TODO architecture metadata and snapshot-backed reference validation.

This is not a semantic acceptance engine. No writes or automatic PASS.
"""
from pathlib import Path
import re

from architecture_support import (ArchitectureCatalog, Mechanism, MAP, MECHANISM_ID, FIELDS, adr_id,
                                  adr_path_id, adr_status, meaningful, has_section_content, mechanism_rows,
                                  section_end)
from common import ContractError, fields, managed_path, nonempty_string
from markdown_support import Markdown, local_link, supported_anchor

IMPACTS = {'UNASSESSED', 'NONE', 'CHANGE'}
ACTIONS = {'NEW', 'EXTEND', 'REUSE', 'AFFECTED', 'REMOVE', 'REPLACE'}
RESULTS = {'NOT_RUN', 'PARTIAL', 'PASS', 'FAIL', 'INCONCLUSIVE'}
RELATIONS = {'IMPLEMENTS', 'AFFECTED_BY', 'PROPOSES_CHANGE', 'VERIFIES'}
ACTIVE_IMPLEMENTATION = {'IN_PROGRESS', 'PARTIAL', 'IMPLEMENTED'}
TERMINAL = {'CLOSED', 'CANCELLED', 'SUPERSEDED'}


def initial_coverage():
    return {'impact': 'UNASSESSED', 'mechanisms': [], 'result': 'NOT_RUN'}


def demand(condition, code, message):
    if not condition:
        raise ContractError(f'{code}: {message}')


def choice(value, allowed, label, code):
    demand(isinstance(value, str) and value in allowed, code, f'invalid {label}: {value!r}')


def shape(value, required, optional, code):
    try:
        fields(value, required, optional)
    except ContractError as exc:
        raise ContractError(f'{code}: {exc}') from exc


def text(value):
    return nonempty_string(value) and value.splitlines() == [value] and meaningful(value)


def validate_architecture_metadata(m):
    code = 'ACOV-TODO-SCHEMA'
    demand('architecture_coverage' in m, code, 'missing architecture_coverage')
    ac = m['architecture_coverage']
    shape(ac, ('impact', 'mechanisms', 'result'), ('assessment', 'legacy'), code)
    choice(ac['impact'], IMPACTS, 'impact', code)
    choice(ac['result'], RESULTS, 'result', code)
    demand(isinstance(ac['mechanisms'], list), code, 'mechanisms must be an array')
    seen = set()
    for item in ac['mechanisms']:
        shape(item, ('id', 'action'), (), code)
        mid = item['id']
        demand(isinstance(mid, str) and MECHANISM_ID.fullmatch(mid), code, 'invalid mechanism ID')
        demand(mid not in seen, code, f'duplicate mechanism {mid}')
        seen.add(mid)
        choice(item['action'], ACTIONS, 'mechanism action', code)
        demand(ac['impact'] != 'NONE' or item['action'] in {'REUSE', 'AFFECTED'}, code,
               'NONE cannot declare a mechanism change')
    if 'legacy' in ac:
        legacy = ac['legacy']
        shape(legacy, ('baseline_commit', 'reason'), (), code)
        demand(isinstance(legacy['baseline_commit'], str) and
               re.fullmatch(r'[0-9a-f]{40}', legacy['baseline_commit']) and text(legacy['reason']),
               code, 'invalid legacy baseline/reason')
        demand(m['execution'] == 'CLOSED' and ac['impact'] == 'UNASSESSED' and
               not seen and ac['result'] == 'NOT_RUN' and 'assessment' not in ac,
               code, 'legacy is only for historical CLOSED without assessment')
    else:
        demand(m['execution'] != 'CLOSED' or ac['result'] == 'PASS' and ac['impact'] != 'UNASSESSED',
               'ACOV-TODO-CLOSURE', 'CLOSED requires eligible Architecture Coverage PASS')
        demand(ac['result'] != 'PASS' or ac['impact'] != 'UNASSESSED', code, 'PASS requires assessed impact')
        needs = ac['result'] != 'NOT_RUN' or (m['design'] == 'ACCEPTED' and
                m['execution'] in ACTIVE_IMPLEMENTATION | {'CLOSED'})
        demand(not needs or 'assessment' in ac, code, 'assessment required')
        demand(not (m['design'] == 'ACCEPTED' and m['execution'] in ACTIVE_IMPLEMENTATION) or
               ac['impact'] != 'UNASSESSED', code, 'implementation requires assessed impact')
        if 'assessment' in ac:
            demand(text(ac['assessment']), code, 'assessment must be a nonempty local reference')
    relations = m.get('related_adrs', [])
    demand(isinstance(relations, list), 'ACOV-ADR-REL', 'related_adrs must be an array')
    seen = set()
    for item in relations:
        shape(item, ('id', 'relation', 'scope'), (), 'ACOV-ADR-REL')
        try:
            adr_id(item['id'])
        except ContractError as exc:
            raise ContractError(f'ACOV-ADR-REF: {exc}') from exc
        choice(item['relation'], RELATIONS, 'relation', 'ACOV-ADR-REL')
        key = item['id'], item['relation']
        demand(key not in seen and text(item['scope']), 'ACOV-ADR-REL', 'duplicate relation or missing scope')
        seen.add(key)
    origins = m.get('origin_adrs', [])
    demand(isinstance(origins, list), 'ACOV-ADR-REF', 'origin_adrs must be an array')
    for item in origins:
        try:
            adr_id(item)
        except ContractError as exc:
            raise ContractError(f'ACOV-ADR-REF: {exc}') from exc
    demand(len(origins) == len(set(origins)), 'ACOV-ADR-REF', 'duplicate origin ADR')


class SnapshotMarkdown(dict):
    """Only parse files reached by referenced L2, through the TaskStore snapshot."""
    def __init__(self, store):
        super().__init__()
        self.store = store

    def get(self, path, default=None):
        if path not in self:
            self[path] = Markdown(self.store.read(path))
        return super().get(path, default)


class TaskArchitecture:
    def __init__(self, store):
        self.store = store
        self.mechanisms = None
        self.adrs = None
        self.adr_paths = None
        self.assessments = {}
        self.checked_views = set()
        self.parsed = SnapshotMarkdown(store)

    def emit(self, level, code, message):
        self.store.diagnostics.add(level, f'{code}: {message}', incomplete=level == 'SKIPPED')

    def read(self, path):
        return self.parsed.get(managed_path(self.store.root, path))

    def load_mechanisms(self):
        if self.mechanisms is not None:
            return self.mechanisms
        md = self.read(MAP)
        demand(md.unclosed_fence is None, 'ACOV-MAP-SCHEMA', 'unclosed SYSTEM_MAP fence')
        entries = {}
        for retired, number, row in mechanism_rows(md):
            mid = row[0]
            demand(MECHANISM_ID.fullmatch(mid) and mid not in entries, 'ACOV-TODO-MECHANISM',
                   f'invalid/duplicate SYSTEM_MAP ID {mid} at line {number}')
            if not retired:
                demand(row[3] in FIELDS['Implementation'] and meaningful(row[1]) and meaningful(row[2]),
                       'ACOV-MAP-SCHEMA', f'{mid}: invalid name, owner or Implementation')
            entries[mid] = retired, number, row
        self.mechanisms = entries
        return entries

    def check_view(self, mid, entry):
        if mid in self.checked_views:
            return
        self.checked_views.add(mid)
        _, number, row = entry
        path = self.store.root / MAP
        md = self.read(path)
        catalog = ArchitectureCatalog(self.store.root, self.parsed, self.store.diagnostics)
        catalog.active[mid] = Mechanism(mid, path, number, row[3])
        resolved = catalog.resolve(path, md, row[4], number, 'ACOV-L2-MISSING', markdown=True, scanned=True)
        if resolved is None:
            return
        target, anchor = resolved
        tmd = self.parsed[target]
        headings = [h for h, slug in tmd.heading_anchors()
                    if h.level == 2 and h.title == f'L2 {mid}' and slug == anchor == f'l2-{mid}']
        demand(len(headings) == 1, 'ACOV-L2-MISSING', f'{mid}: expected exact L2 heading/anchor')
        demand(tmd.unclosed_fence is None, 'ACOV-L2-SCHEMA', f'{mid}: unclosed L2 fence')
        catalog.check_view(target, tmd, headings[0])

    def list_adrs(self):
        directory = managed_path(self.store.root, Path('docs/adr'))
        try:
            paths = tuple(sorted(p for p in directory.iterdir() if p.suffix.lower() == '.md' and p.name != 'README.md'))
        except (FileNotFoundError, NotADirectoryError) as exc:
            raise ContractError('ACOV-ADR-REF: missing ADR directory') from exc
        return paths

    def load_adrs(self):
        if self.adrs is not None:
            return self.adrs
        paths = self.list_adrs()
        entries = {}
        for path in paths:
            mid = adr_path_id(path)
            demand(mid not in entries, 'ACOV-ADR-REF', f'duplicate ADR ID {mid}')
            md = self.read(path)
            demand(md.unclosed_fence is None, 'ACOV-ADR-REF', f'{path.name}: unclosed fence')
            entries[mid] = (path, adr_status(md))
        self.adr_paths, self.adrs = paths, entries
        return entries

    def recheck(self):
        if self.adr_paths is not None:
            demand(self.list_adrs() == self.adr_paths, 'ACOV-ADR-REF', 'ADR catalog changed during operation')

    def guarded(self, code, label, operation):
        try:
            return operation()
        except OSError as exc:
            self.emit('SKIPPED', 'ACOV-UNAVAILABLE', f'{label}: {exc}')
        except ValueError as exc:
            self.emit('ERROR', code, f'{label}: {exc}')
        return None

    def assessment(self, record, raw):
        target, anchor = local_link(self.store.root, record.path, raw, reject_symlinks=True, directory_index=False)
        code = 'ACOV-TODO-SCHEMA'
        demand(target is not None and target.suffix.lower() == '.md' and anchor, code,
               'assessment must address a local Markdown heading')
        if not supported_anchor(anchor):
            self.emit('SKIPPED', 'ACOV-UNAVAILABLE', f'{record.id}: unsupported assessment anchor {anchor}')
            return
        md = self.read(target)
        demand(md.unclosed_fence is None, code, 'unclosed assessment fence')
        matches = [h for h, slug in md.heading_anchors() if slug == anchor and h.title == 'Architecture Coverage']
        demand(len(matches) == 1, code, 'assessment must point to Architecture Coverage heading')
        h = matches[0]
        demand(has_section_content(md, h.line, section_end(md, h)), code, 'empty assessment or placeholder')
        self.assessments[record.id] = target

    def check(self, record):
        m = record.metadata
        ac = m['architecture_coverage']
        if 'legacy' in ac:
            self.emit('WARNING', 'ACOV-TODO-LEGACY', f'{record.id}: verify historical baseline; not a new PASS')
        if 'assessment' in ac:
            self.guarded('ACOV-TODO-SCHEMA', record.id, lambda: self.assessment(record, ac['assessment']))
        if ac['mechanisms']:
            mechanisms = self.guarded('ACOV-TODO-MECHANISM', record.id, self.load_mechanisms)
            if mechanisms is not None:
                for item in ac['mechanisms']:
                    mid = item['id']
                    if mid not in mechanisms:
                        self.emit('ERROR', 'ACOV-TODO-MECHANISM', f'{record.id}: unknown mechanism {mid}')
                    elif mechanisms[mid][0] and m['execution'] not in TERMINAL and item['action'] not in {'REMOVE', 'REPLACE', 'AFFECTED'}:
                        self.emit('ERROR', 'ACOV-TODO-MECHANISM', f'{record.id}: retired mechanism {mid} cannot be {item["action"]}')
                    elif not mechanisms[mid][0] and m['execution'] not in TERMINAL:
                        self.guarded('ACOV-TODO-MECHANISM', record.id, lambda: self.check_view(mid, mechanisms[mid]))
        related = m.get('related_adrs', [])
        refs = {item['id'] for item in related} | set(m.get('origin_adrs', []))
        if refs:
            adrs = self.guarded('ACOV-ADR-REF', record.id, self.load_adrs)
            if adrs is not None:
                for aid in sorted(refs):
                    if aid not in adrs:
                        self.emit('ERROR', 'ACOV-ADR-REF', f'{record.id}: unknown ADR {aid}')
                    elif m['execution'] not in TERMINAL and adrs[aid][1] in {'Superseded', 'Deprecated'}:
                        self.emit('WARNING', 'ACOV-ADR-IMPACT', f'{record.id}: {aid} {adrs[aid][1]}; impact review required')
                for item in related:
                    aid = item['id']
                    if (aid in adrs and adrs[aid][1] == 'Draft' and item['relation'] in {'IMPLEMENTS', 'VERIFIES'}
                            and m['design'] == 'ACCEPTED' and m['execution'] in ACTIVE_IMPLEMENTATION):
                        self.emit('ERROR', 'ACOV-ADR-REL', f'{record.id}: {item["relation"]} requires accepted ADR {aid}')

    def related(self, aid):
        def resolve():
            adr_id(aid)
            catalog = self.load_adrs()
            demand(aid in catalog, 'ACOV-ADR-REF', f'unknown ADR {aid}')
            return catalog[aid]
        return self.guarded('ACOV-ADR-REF', aid, resolve)
