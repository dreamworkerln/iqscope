"""Offline evidence discovery and structure/availability/integrity checks."""
from contextlib import contextmanager
import hashlib
import os
from pathlib import Path
import re
import stat

from common import ContractError, Diagnostics, fields, strict_object
from markdown_support import Markdown
from record_validation import FINDING, finding_fields, finding_ref, require

CHUNK = 1024 * 1024


def relative(value, single=False):
    require(isinstance(value, str) and value, 'expected relative POSIX path')
    parts = value.split('/')
    require(not single or len(parts) == 1, 'run_id must be one component')
    for p in parts:
        require(p and p not in ('.', '..') and not re.search(r'[\x00-\x1f<>:"\\|?*]', p)
                and not p.endswith((' ', '.')) and not re.fullmatch(r'(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\..*)?', p, re.I),
                f'unsafe/nonportable relative path: {value!r}')
    return value


def absolute(value):
    require(isinstance(value, str) and value and not any(ord(c) < 32 for c in value), 'invalid absolute path')
    path = Path(value)
    require(path.is_absolute() and '..' not in path.parts, 'expected native absolute path without traversal')
    return path


def storage_id(value):
    require(isinstance(value, str) and re.fullmatch(r'[A-Za-z0-9_-]+', value), 'invalid storage ID')


def array(value):
    require(isinstance(value, list), 'expected array')
    return value


def artifact_fields(item):
    if 'size' in item:
        require(type(item['size']) is int and item['size'] >= 0, 'size must be nonnegative integer')
    if 'sha256' in item:
        require(isinstance(item['sha256'], str) and re.fullmatch(r'[0-9a-f]{64}', item['sha256']), 'invalid SHA-256')


def parse_locators(obj):
    fields(obj, (), ('local', 'runs'))
    local, runs = array(obj.get('local', [])), array(obj.get('runs', []))
    for item in local:
        fields(item, (), ('path', 'absolute_path', 'size', 'sha256'))
        require(('path' in item) != ('absolute_path' in item), 'local locator requires exactly one path kind')
        relative(item['path']) if 'path' in item else absolute(item['absolute_path'])
        artifact_fields(item)
    for item in runs:
        fields(item, ('run_id', 'manifest'), ('storage', 'absolute_run_path', 'artifacts'))
        require(('storage' in item) != ('absolute_run_path' in item), 'run locator requires exactly one storage kind')
        storage_id(item['storage']) if 'storage' in item else absolute(item['absolute_run_path'])
        relative(item['run_id'], single=True)
        relative(item['manifest'])
        if 'artifacts' in item:
            paths = [relative(p) for p in array(item['artifacts'])]
            require(paths and len(paths) == len(set(paths)), 'artifacts must be nonempty and unique')
    return local, runs


def parse_manifest(obj, run_id):
    fields(obj, ('run_id', 'artifacts'), ('target', 'created', 'environment', 'method', 'scope', 'result', 'limitations'))
    require(obj['run_id'] == run_id, 'manifest run_id mismatch')
    result = {}
    for item in array(obj['artifacts']):
        fields(item, ('path', 'size'), ('sha256',))
        path = relative(item['path'])
        require(path not in result, 'duplicate manifest artifact path')
        artifact_fields(item)
        result[path] = item
    return result


def linklike(st):
    return stat.S_ISLNK(st.st_mode) or bool(getattr(st, 'st_file_attributes', 0) & getattr(stat, 'FILE_ATTRIBUTE_REPARSE_POINT', 0))


def safe_stat(path):
    """Reject symlink components; do not follow special files."""
    for part in reversed(path.parents):
        st = part.lstat()
        require(not linklike(st) and stat.S_ISDIR(st.st_mode), f'{part}: symlink or non-directory ancestor')
    st = path.lstat()
    require(not linklike(st), f'{path}: symlink is not allowed')
    return st


def regular(path):
    st = safe_stat(path)
    require(stat.S_ISREG(st.st_mode), f'{path}: expected regular file')
    return st


def fingerprint(st):
    return st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns, st.st_ctime_ns


@contextmanager
def opened_regular(path):
    before = regular(path)
    flags = os.O_RDONLY | getattr(os, 'O_BINARY', 0) | getattr(os, 'O_NOFOLLOW', 0) | getattr(os, 'O_NONBLOCK', 0)
    with os.fdopen(os.open(path, flags), 'rb') as stream:
        st = os.fstat(stream.fileno())
        require(stat.S_ISREG(st.st_mode) and fingerprint(st) == fingerprint(before), f'{path}: changed before opening')
        yield stream
        require(fingerprint(os.fstat(stream.fileno())) == fingerprint(st) == fingerprint(regular(path)), f'{path}: changed during verification')


def read_json(path):
    with opened_regular(path) as stream:
        return strict_object(stream.read().decode('utf-8'))


def compact_links(md, finding=None):
    ranges = []
    for name in (('Evidence',) if finding else ('Evidence', 'Validation')):
        if any(h.level == 2 and h.title == name for h in md.headings):
            ranges.append(md.section(name))
    # Architecture references are not necessarily evidence. Follow only the
    # explicit Evidence subsection of an assessment, not all its spec/ADR links.
    if finding is None:
        for h in md.headings:
            if h.title != 'Architecture Coverage':
                continue
            end = next((x.line for x in md.headings if x.line > h.line and x.level <= h.level), len(md.lines) + 1)
            for sub in md.headings:
                if h.line < sub.line < end and sub.level == h.level + 1 and sub.title == 'Evidence':
                    stop = next((x.line for x in md.headings if x.line > sub.line and x.level <= sub.level), end)
                    ranges.append((sub.line, min(stop, end)))
    if any(h.level == 2 and h.title == 'Findings' for h in md.headings):
        start, end = md.section('Findings')
        # Only H3 starts another finding. H4+ and arbitrary bold captions
        # remain part of the current field, just as in REVIEW validation.
        # Retain unstructured introductory evidence in historical records.
        sections = [(start, None)]
        sections.extend((h.line, h.title) for h in md.headings if start < h.line < end and h.level == 3)
        sections.append((end, None))
        for (begin, title), (stop, _) in zip(sections, sections[1:]):
            if finding is not None and not (title and title.startswith(finding + ' — ')):
                continue
            for label, number, _, limit in finding_fields(md, begin, stop):
                if label == 'Evidence':
                    ranges.append((number - 1, limit))
    return [raw for n, raw in md.link_uses() if any(a < n < b for a, b in ranges)]


class EvidenceCatalog:
    def __init__(self, store):
        self.store = store
        self.entries, self.edges, self.typed = {}, {}, {}
        for (tid, _), path in store.gate_targets.items():
            self.typed.setdefault(store.records[tid].path, []).append((path, None))
        for tid, path in store.architecture.assessments.items():
            self.typed.setdefault(store.records[tid].path, []).append((path, None))
        for rid, info in store.review_info.items():
            path = store.reviews[rid].path
            for _, raw, allow_finding in info.evidence:
                if allow_finding and FINDING.fullmatch(raw):
                    target, fid = finding_ref(raw)
                    child = (store.reviews[target].path, fid)
                else:
                    child = (store.evidence_path(path, raw), None)
                self.typed.setdefault(path, []).append(child)

    def collect(self, start):
        todo, seen, paths = [(start, None)], set(), set()
        while todo:
            path, scope = todo.pop()
            if (path, scope) in seen:
                continue
            seen.add((path, scope))
            paths.add(path)
            finding = scope[1] if scope is not None and path == scope[0] else None
            node = (path, finding)
            if node not in self.edges:
                self.scan(*node)
            for target, selected in self.edges[node]:
                # Typed edges start a new selection. Ordinary compact links
                # retain the selection when returning to its owning review.
                todo.append((target, (target, selected) if selected is not None else scope))
        return sorted(paths)

    def scan(self, path, finding):
        md = Markdown(self.store.read(path))
        require(md.unclosed_fence is None, f'{path}: unclosed evidence fence')
        if path not in self.entries:
            local, runs = [], []
            if any(h.level == 2 and h.title == 'Evidence Locators' for h in md.headings):
                local, runs = parse_locators(md.json_section('Evidence Locators'))
            for item in local:
                if 'path' in item:
                    try:
                        regular(path.parent / item['path'])
                    except PermissionError as exc:
                        self.store.diagnostics.add('SKIPPED', str(exc), incomplete=True)
                else:
                    self.store.diagnostics.add('WARNING', f'{path}: nonportable absolute evidence path')
                    self.store.diagnostics.add('SKIPPED', f'{path}: external file not checked by structure check')
            for item in runs:
                if 'absolute_run_path' in item:
                    self.store.diagnostics.add('WARNING', f'{path}: nonportable absolute run path')
                self.store.diagnostics.add('SKIPPED', f'{path}: external run {item["run_id"]} not checked by structure check')
            self.entries[path] = local, runs
        # A typed finding reference includes shared record locators and that
        # finding's Evidence links, not unrelated findings or prior history.
        children = list(self.typed.get(path, [])) if finding is None else []
        for raw in compact_links(md, finding):
            target, _ = self.store.resolve_evidence_link(path, raw)
            if target is not None and target.suffix.lower() == '.md' and (target.is_file() or target == self.store.prospective_path):
                children.append((self.store.evidence_path(path, raw), None))
        self.edges[path, finding] = children

    def structure(self):
        for record in list(self.store.records.values()) + list(self.store.reviews.values()):
            try:
                self.collect(record.path)
            except (FileNotFoundError, NotADirectoryError, ValueError, RuntimeError) as exc:
                self.store.error(record.id, exc)
            except OSError as exc:
                self.store.diagnostics.add('SKIPPED', f'ACOV-UNAVAILABLE {record.id}: {exc}', incomplete=True)

    def verify(self, record, hashed):
        diagnostics = Diagnostics()
        checker = ArtifactChecker(self.store.root, diagnostics, hashed)
        for path in self.collect(record.path):
            local, runs = self.entries[path]
            for item in local:
                checker.attempt(lambda: checker.file(path.parent / item['path'] if 'path' in item else absolute(item['absolute_path']), item))
            for item in runs:
                checker.attempt(lambda: checker.run(item))
        if not diagnostics.items:
            diagnostics.add('INFO', 'no declared artifacts; no artifact integrity check applicable')
        diagnostics.emit()
        return diagnostics.exit_code


class ArtifactChecker:
    def __init__(self, root, diagnostics, hashed):
        self.root, self.diagnostics, self.hashed = root, diagnostics, hashed
        self.mapping = None
        self.checked = set()

    def skip(self, message):
        self.diagnostics.add('SKIPPED', message, incomplete=True)

    def attempt(self, action):
        try:
            action()
        except (FileNotFoundError, NotADirectoryError, ContractError, UnicodeError) as exc:
            self.diagnostics.add('ERROR', str(exc))
        except OSError as exc:
            self.skip(str(exc))

    def storages(self):
        if self.mapping is None:
            try:
                obj = read_json(self.root / 'evidence.local.json')
                fields(obj, ('storages',))
                require(isinstance(obj['storages'], dict), 'storages must be object')
                for key, value in obj['storages'].items():
                    storage_id(key)
                    absolute(value)
                self.mapping = obj['storages']
            except FileNotFoundError:
                self.mapping = {}
            except (ValueError, OSError) as exc:
                self.skip(f'evidence.local.json: invalid/unavailable configuration: {exc}')
                self.mapping = {}
        return self.mapping

    def run(self, locator):
        if 'storage' in locator:
            name = locator['storage']
            mapping = self.storages()
            if name not in mapping:
                self.skip(f'{name}: storage not configured')
                return
            root = absolute(mapping[name])
            try:
                if not stat.S_ISDIR(safe_stat(root).st_mode):
                    self.skip(f'{name}: configured storage is not a directory')
                    return
            except FileNotFoundError:
                self.skip(f'{name}: storage unavailable')
                return
            run = root / locator['run_id']
        else:
            run = absolute(locator['absolute_run_path'])
        require(stat.S_ISDIR(safe_stat(run).st_mode), f'{run}: run is not a directory')
        manifest = parse_manifest(read_json(run / locator['manifest']), locator['run_id'])
        selected = locator.get('artifacts', list(manifest))
        require(all(p in manifest for p in selected), 'selected artifact missing from manifest')
        if not selected:
            self.diagnostics.add('INFO', f'{run}: no declared artifacts')
        for path in selected:
            self.attempt(lambda: self.file(run / path, manifest[path]))

    def file(self, path, item):
        key = (path, item.get('size'), item.get('sha256'))
        if key in self.checked:
            return
        self.checked.add(key)
        with opened_regular(path) as stream:
            if self.hashed:
                size = os.fstat(stream.fileno()).st_size
                require('size' not in item or size == item['size'], f'{path}: size mismatch')
                if 'sha256' not in item:
                    self.skip(f'{path}: no declared SHA-256; integrity not verified')
                    return
                digest = hashlib.sha256()
                count = 0
                while True:
                    chunk = stream.read(CHUNK)
                    if not chunk:
                        break
                    count += len(chunk)
                    digest.update(chunk)
                require(count == size and digest.hexdigest() == item['sha256'], f'{path}: SHA-256 or streamed size mismatch')
        self.diagnostics.add('INFO', f'{path}: {"SHA-256 verified" if self.hashed else "available"}')
