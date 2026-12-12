#!/usr/bin/env python3
"""Check the documented subset of Markdown navigation and metadata; read only."""

import argparse
from collections import defaultdict, deque
from pathlib import Path
import re
from urllib.parse import unquote, urlsplit

ENTRY_FILES = ('AGENTS.md', 'ROADMAP.md', 'PROGRESS.md', 'docs/README.md',
               'docs/ARCHITECTURE.md', 'docs/architecture/SYSTEM_MAP.md')
DESIGN = {'Draft', 'Accepted', 'Superseded', 'Deprecated'}
FIELDS = {'Design': DESIGN, 'Implementation': {'Planned', 'Partial', 'Implemented'},
          'Verification': {'Not tested', 'Partial', 'Failed', 'Verified'}}
COMPONENT_DIRS = ('systems', 'specifications', 'contracts')
LINK = re.compile(r'(?<!\!)\[[^\]\n]+\]\(\s*(<[^>\n]+>|[^\s()]+)(?:\s+[^\n)]*)?\s*\)')
REFERENCE = re.compile(r'^\s{0,3}\[[^\]\n]+\]:\s*(<[^>\n]+>|\S+)')
FENCE = re.compile(r'^\s{0,3}(`{3,}|~{3,})')
INLINE_CODE = re.compile(r'(`+).*?\1')
ADR_NAME = re.compile(r'ADR-(\d+)-[^/]+\.md\Z')


def visible_lines(content):
    fence = None
    for number, line in enumerate(content.splitlines(), 1):
        marker = FENCE.match(line)
        if marker:
            token = marker.group(1)
            if fence is None:
                fence = token
            elif token[0] == fence[0] and len(token) >= len(fence):
                fence = None
            continue
        if fence is None:
            yield number, INLINE_CODE.sub('', line)


def local_destination(root, source, raw):
    url = raw.strip('<>')
    parsed = urlsplit(url)
    if parsed.scheme or parsed.netloc or not parsed.path:
        return None
    path = unquote(parsed.path)
    if path.startswith('/'):
        raise ValueError('absolute local path is not portable')
    target = (source.parent / path).resolve()
    if not target.is_relative_to(root):
        raise ValueError('link escapes project root')
    if not target.exists():
        raise ValueError('missing target')
    if target.is_dir() and (target / 'README.md').is_file():
        target = target / 'README.md'
    return target


def check(root):
    root = root.resolve()
    errors, warnings = [], []
    documents = set()
    for name in ENTRY_FILES:
        path = root / name
        if path.is_file():
            documents.add(path)
        else:
            errors.append(f'{name}: missing entry point')
    if (root / 'README.md').is_file():
        documents.add(root / 'README.md')
    documents.update((root / 'docs').rglob('*.md'))
    edges = defaultdict(set)
    ids = {}
    for path in sorted(documents):
        rel = path.relative_to(root).as_posix()
        lines = list(visible_lines(path.read_text(encoding='utf-8')))
        metadata = defaultdict(list)
        for number, line in lines:
            field = re.match(r'^- (Design|Implementation|Verification|Status|Superseded by):\s*(.*?)\s*$', line)
            if field:
                metadata[field.group(1)].append(field.group(2))
            match = REFERENCE.match(line)
            destinations = [m.group(1) for m in LINK.finditer(line)]
            if match:
                destinations.append(match.group(1))
            for raw in destinations:
                try:
                    target = local_destination(root, path, raw)
                    if target is not None:
                        edges[path].add(target)
                except ValueError as exc:
                    errors.append(f'{rel}:{number}: {raw}: {exc}')
        if path.name == 'README.md':
            continue
        if rel.startswith('docs/adr/'):
            name_match = ADR_NAME.fullmatch(path.name)
            if not name_match:
                errors.append(f'{rel}: expected ADR-NNN-topic.md')
            else:
                adr_id = int(name_match.group(1))
                if adr_id in ids:
                    errors.append(f'{rel}: duplicate ADR ID {adr_id} (also {ids[adr_id]})')
                ids[adr_id] = rel
            if len(metadata['Status']) != 1 or metadata['Status'][0] not in DESIGN:
                errors.append(f'{rel}: missing/invalid ADR Status')
            if metadata['Status'] == ['Superseded']:
                values = metadata['Superseded by']
                targets = []
                for value in values:
                    for match in LINK.finditer(value):
                        try:
                            target = local_destination(root, path, match.group(1))
                            if (target in documents and target != path and
                                    target.is_relative_to(root / 'docs/adr') and
                                    ADR_NAME.fullmatch(target.name)):
                                targets.append(target)
                        except ValueError:
                            pass  # reported by general link check
                if not targets:
                    errors.append(f'{rel}: Superseded ADR requires a local replacement ADR link')
        if any(rel.startswith(f'docs/architecture/{kind}/') for kind in COMPONENT_DIRS):
            for field, allowed in FIELDS.items():
                values = metadata[field]
                if len(values) != 1 or values[0] not in allowed:
                    errors.append(f'{rel}: missing/invalid {field}')
    queue = deque(root / name for name in (*ENTRY_FILES, 'README.md') if (root / name).is_file())
    visited = set()
    while queue:
        path = queue.popleft()
        if path not in visited:
            visited.add(path)
            queue.extend(edges[path] - visited)
    for path in sorted(documents - visited):
        errors.append(f'{path.relative_to(root)}: unreachable documentation')
    agents = root / 'AGENTS.md'
    if agents.is_file() and agents.stat().st_size > 10 * 1024:
        warnings.append('AGENTS.md exceeds 10 KiB suggested size; review context routing')
    return errors, warnings, len(documents)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path('.'))
    args = parser.parse_args()
    errors, warnings, count = check(args.root)
    for issue in warnings:
        print(f'WARNING: {issue}')
    for issue in errors:
        print(f'ERROR: {issue}')
    print(f'{count} Markdown documents; {len(errors)} errors; {len(warnings)} warnings')
    return int(bool(errors))


if __name__ == '__main__':
    raise SystemExit(main())
