#!/usr/bin/env python3
"""Read-only checks for documented Markdown paths, anchors and architecture metadata."""
import argparse
from collections import defaultdict, deque
import os
from pathlib import Path
import re
import sys

# Read-only CLI must not create bytecode caches in the checkout.
sys.dont_write_bytecode = True

from common import ContractError, Diagnostics, project_root
from markdown_support import (Markdown, local_destination, local_link,
                              supported_anchor)

ENTRY_FILES = ('AGENTS.md', 'ROADMAP.md', 'PROGRESS.md', 'docs/README.md',
               'docs/ARCHITECTURE.md', 'docs/architecture/SYSTEM_MAP.md')
OPTIONAL_ENTRIES = ('README.md', 'TODO_INVENTORY.md', 'REVIEW_INVENTORY.md')
DESIGN = {'Draft', 'Accepted', 'Superseded', 'Deprecated'}
FIELDS = {'Design': DESIGN, 'Implementation': {'Planned', 'Partial', 'Implemented'},
          'Verification': {'Not tested', 'Partial', 'Failed', 'Verified'}}
COMPONENT_DIRS = ('systems', 'specifications', 'contracts')
ADR_NAME = re.compile(r'ADR-(\d+)-[^/]+\.md\Z')


def walk_markdown(root, diagnostics):
    if root.is_symlink():
        diagnostics.add('WARNING', f'{root}: symlink tree skipped')
        return
    if not root.exists():
        return
    if not root.is_dir():
        diagnostics.add('ERROR', f'{root}: expected documentation directory')
        return

    def onerror(exc):
        diagnostics.add('SKIPPED', str(exc), incomplete=True)

    for folder, dirs, names in os.walk(root, followlinks=False, onerror=onerror):
        directory = Path(folder)
        for name in sorted(dirs):
            if (directory / name).is_symlink():
                dirs.remove(name)
                diagnostics.add('WARNING', f'{directory / name}: symlink tree skipped')
        dirs.sort()
        for name in sorted(names):
            path = directory / name
            if path.suffix.lower() != '.md':
                continue
            if path.is_symlink():
                diagnostics.add('WARNING', f'{path}: symlink document skipped')
            elif path.is_file():
                yield path


def inspect(root):
    root = project_root(root)
    diagnostics = Diagnostics()
    documents, entrypoints = set(), set()
    for name in (*ENTRY_FILES, *OPTIONAL_ENTRIES):
        path = root / name
        if path.is_symlink() or any(p.is_symlink() for p in path.parents if p != root and p.is_relative_to(root)):
            diagnostics.add('ERROR' if name in ENTRY_FILES else 'WARNING',
                            f'{name}: symlink entry skipped')
        elif path.is_file():
            documents.add(path)
            entrypoints.add(path)
        elif name in ENTRY_FILES:
            diagnostics.add('ERROR', f'{name}: missing entry point')
        elif path.exists():
            diagnostics.add('ERROR', f'{name}: expected file')
    for domain in ('docs', 'todos', 'reviews'):
        documents.update(walk_markdown(root / domain, diagnostics))
    parsed = {}
    for path in sorted(documents):
        try:
            parsed[path] = Markdown(path.read_text(encoding='utf-8'))
        except UnicodeError as exc:
            diagnostics.add('ERROR', f'{path.relative_to(root)}: invalid UTF-8: {exc}')
        except OSError as exc:
            diagnostics.add('SKIPPED', str(exc), incomplete=True)
    edges = defaultdict(set)
    ids = {}
    for path, md in parsed.items():
        rel = path.relative_to(root).as_posix()
        metadata = defaultdict(list)
        replacement_lines = set()
        if md.unclosed_fence is not None:
            diagnostics.add('ERROR', f'{rel}:{md.unclosed_fence}: unclosed Markdown fence')
        for number, line in md.visible:
            field = re.match(r'^- (Design|Implementation|Verification|Status|Superseded by):\s*(.*?)\s*$', line)
            if field:
                metadata[field[1]].append(field[2])
                if field[1] == 'Superseded by':
                    replacement_lines.add(number)
        # Validate every declaration, but only a use is navigable.
        declarations = {n for n, _, _ in md.reference_definitions()}
        for number, raw in md.destinations():
            try:
                target, fragment = local_link(root, path, raw)
                if target is None:
                    continue
                if number not in declarations:
                    edges[path].add(target)
                if fragment and target.suffix.lower() == '.md':
                    if target not in parsed or not supported_anchor(fragment):
                        diagnostics.add('SKIPPED', f'{rel}:{number}: {raw}: unsupported/unscanned anchor')
                    elif fragment not in parsed[target].anchors():
                        raise ContractError('missing heading anchor')
            except (ValueError, OSError) as exc:
                diagnostics.add('ERROR', f'{rel}:{number}: {raw}: {exc}')
        if path.name == 'README.md':
            continue
        if rel.startswith('docs/adr/'):
            name = ADR_NAME.fullmatch(path.name)
            if not name:
                diagnostics.add('ERROR', f'{rel}: expected ADR-NNN-topic.md')
            else:
                adr_id = int(name[1])
                if adr_id in ids:
                    diagnostics.add('ERROR', f'{rel}: duplicate ADR ID {adr_id} (also {ids[adr_id]})')
                ids[adr_id] = rel
            if len(metadata['Status']) != 1 or metadata['Status'][0] not in DESIGN:
                diagnostics.add('ERROR', f'{rel}: missing/invalid ADR Status')
            if metadata['Status'] == ['Superseded']:
                targets = []
                for number, raw in md.link_uses():
                    if number not in replacement_lines:
                        continue
                    try:
                        target = local_destination(root, path, raw)
                        if (target in parsed and target != path
                                and target.is_relative_to(root / 'docs/adr')
                                and ADR_NAME.fullmatch(target.name)):
                            targets.append(target)
                    except (ValueError, OSError):
                        pass
                if not targets:
                    diagnostics.add('ERROR', f'{rel}: Superseded ADR requires a local replacement ADR link')
        if any(rel.startswith(f'docs/architecture/{kind}/') for kind in COMPONENT_DIRS):
            for field, allowed in FIELDS.items():
                values = metadata[field]
                if len(values) != 1 or values[0] not in allowed:
                    diagnostics.add('ERROR', f'{rel}: missing/invalid {field}')
    # Preserve architecture reachability. Managed task/review records are
    # discovered independently, not required to be linked by docs indexes.
    queue = deque(sorted(entrypoints))
    visited = set()
    while queue:
        path = queue.popleft()
        if path not in visited:
            visited.add(path)
            queue.extend(sorted(edges[path] - visited))
    for path in sorted(documents - visited):
        if path.is_relative_to(root / 'docs'):
            diagnostics.add('ERROR', f'{path.relative_to(root)}: unreachable documentation')
    agents = root / 'AGENTS.md'
    if agents in parsed and agents.stat().st_size > 10 * 1024:
        diagnostics.add('WARNING', 'AGENTS.md exceeds 10 KiB suggested size; review context routing')
    return diagnostics, len(documents)


def check(root):
    """Compatibility of the existing Python regression-test interface."""
    diagnostics, count = inspect(root)
    return diagnostics.messages('ERROR'), diagnostics.messages('WARNING'), count


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path('.'))
    parser.add_subparsers(dest='command', required=True).add_parser('check', help='read-only documentation checks')
    args = parser.parse_args(argv)
    try:
        diagnostics, count = inspect(args.root)
    except (ContractError, OSError, RuntimeError) as exc:
        print(f'SKIPPED: {exc}')
        return 2
    diagnostics.emit()
    print(f'{count} Markdown documents; {len(diagnostics.messages("ERROR"))} errors; '
          f'{len(diagnostics.messages("WARNING"))} warnings; '
          f'{len(diagnostics.messages("SKIPPED"))} skipped')
    return diagnostics.exit_code


if __name__ == '__main__':
    raise SystemExit(main())
