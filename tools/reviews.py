#!/usr/bin/env python3
"""Offline review records; no automatic triage, judgment or acceptance."""
import argparse
import datetime
import json
from pathlib import Path
import sys

sys.dont_write_bytecode = True

from common import ContractError, atomic_create, atomic_replace, project_root, verify_snapshot
from markdown_support import Markdown
from record_support import Record, allocate, create_record, make_slug
from record_validation import search_details
from review_model import (ARCHITECTURE_DIRECTIONS, ARCHITECTURE_PROFILE, AUDIT_SCOPES,
                          COVERAGE_HEADER, MODES, TYPES, UNRESOLVED, inventory, ordered, parse_review)
from task_model import TaskStore


def history(store, rid):
    graph = {key: record.metadata.get('previous_reviews', []) for key, record in store.reviews.items()}
    neighbors = {key: set(targets) for key, targets in graph.items()}
    for key, targets in graph.items():
        for target in targets:
            neighbors[target].add(key)
    seen, todo = set(), [rid]
    while todo:
        key = todo.pop()
        if key not in seen:
            seen.add(key)
            todo.extend(neighbors[key] - seen)
    for key in ordered(store):
        if key in seen:
            print(f'{key} {store.reviews[key].metadata["verdict"] or "UNKNOWN"}')
            for previous in graph[key]:
                print(f'  {key} previous_review {previous}')


def new_review(store, args):
    if args.audit_scope is not None and args.type != 'ARCHITECTURE_REVIEW':
        raise ContractError('--audit-scope requires --type ARCHITECTURE_REVIEW')
    rid = allocate('REVIEW', store.reviews, store.review_retired, store.review_ranges, args.reservation_owner)
    slug = make_slug(args.title, args.slug)
    date = datetime.date.today().isoformat()
    target = dict(repository=args.repository, commit=args.commit, checkout=args.checkout)
    for key in ('branch', 'snapshot_evidence'):
        value = getattr(args, key)
        if value is not None:
            target[key] = value
    metadata = dict(id=rid, title=args.title, type=args.type, status='IN_PROGRESS', verdict='NOT_ISSUED',
                    reviewer=args.reviewer, review_mode=args.mode, created=date, updated=date, target=target)
    if args.audit_scope is not None:
        metadata.update(audit_profile=ARCHITECTURE_PROFILE, audit_scope=args.audit_scope)
    contracts = args.contracts if args.contracts is not None else 'Not yet established; record applicable contracts before review proceeds.'
    content = '# ' + args.title + '\n\n## Metadata\n\n```json\n' + json.dumps(metadata, ensure_ascii=False, indent=2) + '\n```\n\n## Scope\n\n' + args.scope.strip() + '\n\n## Governing Contracts\n\n' + contracts.strip() + '\n'
    if args.type == 'IMPLEMENTATION_ENGINEERING_AUDIT':
        content += '\n## Audit Coverage\n\n| Direction | Method / scope | Status | Evidence / limitations |\n| --- | --- | --- | --- |\n| Requested scope | Not yet assessed | NOT_CHECKED | New review; no evidence yet. |\n'
    if args.audit_scope is not None:
        content += '\n## Audit Coverage\n\n| ' + ' | '.join(COVERAGE_HEADER) + ' |\n| --- | --- | --- | --- |\n'
        for direction in ARCHITECTURE_DIRECTIONS:
            content += f'| {direction} | Not yet assessed | NOT_CHECKED | New review; no evidence yet. |\n'
    path = store.root / 'reviews' / f'{rid}_{slug}' / 'REVIEW.md'
    md = Markdown(content)
    if md.metadata() != metadata:
        raise ContractError('invalid generated metadata')
    record = Record(rid, path, False, metadata)
    info = parse_review(record, md)
    if info.triage or info.reassessment or any(h.level == 2 and h.title == 'Addenda' for h in md.headings):
        raise ContractError('new review cannot record dispositions/history; edit after creation')
    store.preflight_new(record, content, info.evidence)
    store.recheck()
    verify_snapshot(store.root, store.snapshot)
    path = create_record(store.root, 'REVIEW', rid, slug, content, owner=args.reservation_owner)
    print(f'{rid} created: {path.relative_to(store.root)}; run reviews.py index after reviewing')
    if args.contracts is None:
        print('Record governing contracts before review proceeds.')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path('.'))
    sub = parser.add_subparsers(dest='command', required=True)
    for name in ('check', 'index', 'pending', 'triage'):
        sub.add_parser(name)
    for name in ('show', 'history'):
        sub.add_parser(name).add_argument('id')
    sub.add_parser('search').add_argument('query')
    evidence = sub.add_parser('evidence')
    evidence.add_argument('id')
    evidence.add_argument('--hash', action='store_true')
    new = sub.add_parser('new')
    new.add_argument('title')
    new.add_argument('--type', required=True, choices=sorted(TYPES))
    new.add_argument('--reviewer', required=True)
    new.add_argument('--mode', required=True, choices=sorted(MODES))
    new.add_argument('--repository', required=True)
    new.add_argument('--commit', required=True)
    new.add_argument('--checkout', required=True, choices=['CLEAN', 'DIRTY'])
    new.add_argument('--scope', required=True)
    new.add_argument('--audit-scope', choices=sorted(AUDIT_SCOPES),
                     help='initialize WF-21 profile for ARCHITECTURE_REVIEW')
    for name in ('contracts', 'branch', 'snapshot-evidence', 'slug', 'reservation-owner'):
        new.add_argument('--' + name)
    args = parser.parse_args(argv)
    try:
        root = project_root(args.root)
        store = TaskStore(root)
        command = args.command
        if command in ('check', 'index'):
            generated = inventory(store, stale=command == 'check', activate=command == 'index')
        store.diagnostics.emit()
        if store.diagnostics.exit_code:
            return store.diagnostics.exit_code
        if command == 'check':
            print(f'{len(store.reviews)} REVIEW records; no formal errors (not acceptance)')
        elif command == 'index':
            original, replacement = generated
            path = root / 'REVIEW_INVENTORY.md'
            if original is None:
                atomic_create(root, path, replacement, sources=store.snapshot, recheck=store.recheck)
                print('Activated REVIEW_INVENTORY.md')
            else:
                changed = atomic_replace(root, path, original, replacement, sources=store.snapshot, recheck=store.recheck)
                print('Updated REVIEW_INVENTORY.md' if changed else 'REVIEW_INVENTORY.md unchanged')
        elif command in ('show', 'history', 'evidence'):
            if args.id not in store.reviews:
                raise ContractError(f'unknown review ID {args.id}')
            if command == 'show':
                record = store.reviews[args.id]
                print(record.path.relative_to(root))
                print(store.read(record.path), end='')
            elif command == 'history':
                history(store, args.id)
            else:
                for label, raw, _ in store.review_info[args.id].evidence:
                    print(f'{label}: {raw}')
                return store.evidence.verify(store.reviews[args.id], args.hash)
        elif command in ('pending', 'triage', 'search'):
            if command == 'search' and not args.query.strip():
                raise ContractError('empty search query')
            for rid in ordered(store):
                record, info = store.reviews[rid], store.review_info[rid]
                if command == 'pending' and record.metadata['status'] in ('IN_PROGRESS', 'BLOCKED'):
                    print(f'{rid} {record.metadata["status"]} {record.metadata["title"]}')
                    for blocker in record.metadata.get('blockers', []):
                        print('  ' + blocker['reason'])
                elif command == 'triage':
                    for fid in sorted(info.findings, key=lambda x: int(x[1:])):
                        if info.disposition(fid) in UNRESOLVED:
                            print(f'{rid}/{fid} {info.disposition(fid)}')
                elif command == 'search':
                    for path in search_details(store, record, args.query.casefold()):
                        print(f'{rid} {path.relative_to(root)}')
        elif command == 'new':
            new_review(store, args)
        return 0
    except (ContractError, OSError, UnicodeError, RuntimeError) as exc:
        print(f'SKIPPED: {exc}')
        return 2


if __name__ == '__main__':
    raise SystemExit(main())
