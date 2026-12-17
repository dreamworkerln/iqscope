#!/usr/bin/env python3
"""Offline TODO operations. READY is technical scheduling, not authorization."""
import argparse
import datetime
import json
from pathlib import Path
import sys

sys.dont_write_bytecode = True

from common import ContractError, atomic_replace, project_root, verify_snapshot
from markdown_support import Markdown
from record_validation import search_details
from record_support import Record, allocate, create_record, make_slug
from task_model import TaskStore, scheduling, validate_body, validate_metadata
from task_architecture import initial_coverage


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path('.'))
    sub = parser.add_subparsers(dest='command', required=True)
    for name in ('check', 'index', 'ready', 'blocked', 'graph'):
        sub.add_parser(name)
    sub.add_parser('show').add_argument('id')
    sub.add_parser('search').add_argument('query')
    sub.add_parser('related-adr').add_argument('id')
    new = sub.add_parser('new')
    new.add_argument('title')
    new.add_argument('--description', required=True)
    new.add_argument('--slug')
    new.add_argument('--reservation-owner')
    evidence = sub.add_parser('evidence')
    evidence.add_argument('id')
    evidence.add_argument('--hash', action='store_true')
    args = parser.parse_args(argv)
    try:
        root = project_root(args.root)
        store = TaskStore(root)
        command = args.command
        if command in ('check', 'index'):
            inventory = store.inventory(stale=command == 'check', required=command == 'index')
        else:
            inventory = None
        adr = store.architecture.related(args.id) if command == 'related-adr' else None
        store.diagnostics.emit()
        if store.diagnostics.exit_code:
            return store.diagnostics.exit_code
        if command == 'check':
            print(f'{len(store.records)} TODO records; no formal errors (not acceptance)')
        elif command == 'index':
            original, replacement = inventory
            changed = atomic_replace(root, root / 'TODO_INVENTORY.md', original, replacement,
                                     sources=store.snapshot, recheck=store.recheck)
            print('Updated TODO_INVENTORY.md' if changed else 'TODO_INVENTORY.md unchanged')
        elif command in ('ready', 'blocked'):
            for tid in store.ordered():
                record = store.records[tid]
                state, reasons = scheduling(record.metadata, store.records)
                if (command == 'ready' and state == 'READY' or command == 'blocked' and state in ('WAITING', 'BLOCKED', 'DEFERRED')):
                    print(f'{tid} {state} [{record.metadata["design"]}] {record.metadata["title"]}')
                    for reason in reasons:
                        print('  ' + reason)
            print('Technical scheduling only; not permission.')
        elif command == 'graph':
            for tid in store.ordered():
                m = store.records[tid].metadata
                print(tid)
                for dep in m.get('depends_on', []):
                    print(f'  {tid} depends_on {dep}')
                if 'superseded_by' in m:
                    print(f'  {tid} superseded_by {m["superseded_by"]}')
        elif command in ('show', 'evidence'):
            if args.id not in store.records:
                raise ContractError(f'unknown task ID {args.id}')
            record = store.records[args.id]
            if command == 'show':
                print(record.path.relative_to(root))
                print(store.read(record.path), end='')
            else:
                for gate in record.metadata.get('validation_gates', []):
                    print(f'{gate["id"]}: {gate["result"]}; {gate.get("evidence", "no record")}')
                return store.evidence.verify(record, args.hash)
        elif command == 'related-adr':
            store.recheck()
            verify_snapshot(root, store.snapshot)
            path, status = adr
            print(f'{args.id} [{status}] {path.relative_to(root)}')
            count = 0
            for tid in store.ordered():
                record = store.records[tid]
                m = record.metadata
                rows = [(r['relation'], r['scope']) for r in m.get('related_adrs', []) if r['id'] == args.id]
                if not rows and args.id in m.get('origin_adrs', []):
                    rows.append(('ORIGIN', 'origin only'))
                for relation, scope in sorted(rows):
                    print(f'{tid} {m["execution"]} {relation} {scope} '
                          f'{"archive" if record.archived else "active"} {record.path.relative_to(root)}')
                    count += 1
            if not count:
                print('INFO: no related TODO records')
        elif command == 'search':
            if not args.query.strip():
                raise ContractError('empty search query')
            for tid in store.ordered():
                for path in search_details(store, store.records[tid], args.query.casefold()):
                    print(f'{tid} {path.relative_to(root)}')
        elif command == 'new':
            tid = allocate('TODO', store.records, store.retired, store.ranges, args.reservation_owner)
            slug = make_slug(args.title, args.slug)
            date = datetime.date.today().isoformat()
            metadata = dict(id=tid, title=args.title, design='DRAFT', execution='OPEN', verification='NOT_RUN', created=date, updated=date, architecture_coverage=initial_coverage())
            validate_metadata(metadata)
            content = '# ' + args.title + '\n\n## Metadata\n\n```json\n' + json.dumps(metadata, ensure_ascii=False, indent=2) + '\n```\n\n## Description\n\n' + args.description.strip() + '\n'
            md = Markdown(content)
            if md.metadata() != metadata:
                raise ContractError('invalid generated metadata')
            record = Record(tid, root / 'todos' / f'{tid}_{slug}' / 'TODO.md', False, metadata)
            validate_body(record, md, store)
            store.preflight_new(record, content)
            store.recheck()
            verify_snapshot(root, store.snapshot)
            path = create_record(root, 'TODO', tid, slug, content, owner=args.reservation_owner)
            print(f'{tid} created: {path.relative_to(root)}; run tasks.py index after reviewing')
        return 0
    except (ContractError, OSError, UnicodeError, RuntimeError) as exc:
        print(f'SKIPPED: {exc}')
        return 2


if __name__ == '__main__':
    raise SystemExit(main())
