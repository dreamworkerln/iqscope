"""Common record identity, discovery and reservation helpers."""
from dataclasses import dataclass
from pathlib import Path
import re

from common import (ContractError, fields, managed_path, nonempty_string,
                    positive_int, strict_object, valid_date)
from markdown_support import Markdown

DOMAINS = {'TODO': 'todos', 'REVIEW': 'reviews'}
SLUG = re.compile(r'[A-Z0-9](?:[A-Z0-9_]{0,78}[A-Z0-9])?\Z')


def format_id(domain, number):
    if domain not in DOMAINS or not positive_int(number):
        raise ContractError('invalid record ID number or domain')
    return f'{domain}_{number:03d}'


def id_number(domain, value):
    if domain not in DOMAINS or not isinstance(value, str):
        raise ContractError('invalid record ID')
    m = re.fullmatch(domain + r'_([0-9]{3,})', value)
    if not m or int(m[1]) <= 0 or value != format_id(domain, int(m[1])):
        raise ContractError(f'{value}: noncanonical {domain} ID')
    return int(m[1])


def directory_id(domain, name):
    m = re.fullmatch(domain + r'_([0-9]+)_(.+)', name)
    if not m or not SLUG.fullmatch(m[2]):
        raise ContractError(f'{name}: malformed record directory name')
    value = f'{domain}_{m[1]}'
    id_number(domain, value)
    return value


def make_slug(title, slug=None):
    if slug is None:
        slug = re.sub(r'[^A-Z0-9]+', '_', title.upper()).strip('_')[:80].rstrip('_')
    if not isinstance(slug, str) or not SLUG.fullmatch(slug):
        raise ContractError('provide a portable --slug (A-Z, 0-9, underscore)')
    return slug


@dataclass(frozen=True)
class Record:
    id: str
    path: Path
    archived: bool
    metadata: dict


def discover(root, domain):
    """Return records and errors; do not infer valid readiness on errors."""
    records, errors = {}, []
    try:
        parent = managed_path(root, DOMAINS[domain])
    except (ContractError, KeyError) as exc:
        return records, [str(exc)]
    if not parent.exists():
        return records, errors
    for area, archived in ((parent, False), (parent / 'archive', True)):
        try:
            managed_path(root, area)
            if not area.exists():
                continue
            if not area.is_dir():
                raise ContractError(f'{area}: expected directory')
            children = sorted(area.iterdir())
        except (ContractError, OSError) as exc:
            errors.append(str(exc))
            continue
        for child in children:
            if not child.name.upper().startswith(domain + '_'):
                continue
            try:
                managed_path(root, child)
                if child.is_file() and child.suffix.lower() == '.md':
                    raise ContractError('legacy flat record requires migration')
                value = directory_id(domain, child.name)
                if not child.is_dir():
                    raise ContractError('expected record directory')
                path = managed_path(root, child / f'{domain}.md')
                if not path.is_file():
                    raise ContractError(f'missing main file {domain}.md')
                metadata = Markdown(path.read_text(encoding='utf-8')).metadata()
                if metadata.get('id') != value:
                    raise ContractError('directory ID does not match metadata')
                if value in records:
                    raise ContractError(f'duplicate ID {value} (also {records[value].path})')
                records[value] = Record(value, path, archived, metadata)
            except (ContractError, OSError, UnicodeError) as exc:
                errors.append(f'{child}: {exc}')
    return records, errors


def reservations(root, domain, records):
    path = managed_path(root, Path(DOMAINS[domain]) / 'ID_RESERVATIONS.json')
    if not path.exists():
        return set(), []
    obj = strict_object(path.read_text(encoding='utf-8'))
    fields(obj, (), ('retired', 'reservations'))
    retired, ranges = set(), []
    for key in ('retired', 'reservations'):
        if not isinstance(obj.get(key, []), list):
            raise ContractError(f'{key}: expected array')
    for item in obj.get('retired', []):
        fields(item, ('id', 'reason'))
        n = id_number(domain, item['id'])
        if not nonempty_string(item['reason']) or n in retired or item['id'] in records:
            raise ContractError(f'{item["id"]}: invalid, duplicate or active retired ID')
        retired.add(n)
    for item in obj.get('reservations', []):
        fields(item, ('from', 'to', 'owner', 'created'))
        lo, hi, owner = item['from'], item['to'], item['owner']
        if (not positive_int(lo) or not positive_int(hi) or lo > hi
                or not nonempty_string(owner) or not valid_date(item['created'])):
            raise ContractError('invalid reservation')
        if any(lo <= b and a <= hi for a, b, _ in ranges):
            raise ContractError('overlapping reservation ranges')
        ranges.append((lo, hi, owner))
    return retired, sorted(ranges)


def allocate(domain, records, retired, ranges, owner=None):
    used = {id_number(domain, value) for value in records} | retired
    if owner is None:
        return format_id(domain, max(used | {hi for _, hi, _ in ranges} | {0}) + 1)
    for lo, hi, current in ranges:
        if current == owner:
            candidate = lo
            while candidate in used:
                candidate += 1
            if candidate <= hi:
                return format_id(domain, candidate)
    raise ContractError(f'no free reserved ID for {owner}')


def create_record(root, domain, value, slug, content, *, owner=None):
    """Exclusive creation, then recheck IDs. Partial writes are reported.

    Caller must authorize and validate the full record schema and allocate
    ID with the intended reservation owner. Recheck allocation before writing.
    No distributed concurrency guarantee.
    """
    id_number(domain, value)
    slug = make_slug('', slug)
    if Markdown(content).metadata().get('id') != value:
        raise ContractError('new record metadata ID mismatch')
    records, errors = discover(root, domain)
    if errors:
        raise ContractError('; '.join(errors))
    if value in records:
        raise ContractError(f'{value}: already exists')
    retired, ranges = reservations(root, domain, records)
    if id_number(domain, value) in retired:
        raise ContractError(f'{value}: retired')
    if allocate(domain, records, retired, ranges, owner) != value:
        raise ContractError(f'{value}: stale allocation or reservation owner mismatch')
    parent = managed_path(root, DOMAINS[domain])
    parent.mkdir(exist_ok=True)
    directory = managed_path(root, parent / f'{value}_{slug}')
    directory.mkdir()
    path = directory / f'{domain}.md'
    try:
        managed_path(root, path)
        with path.open('x', encoding='utf-8', newline='\n') as stream:
            stream.write(content)
        records, errors = discover(root, domain)
        if errors or records.get(value) is None or records[value].path != path:
            raise ContractError('; '.join(errors) or 'post-create record missing')
        if reservations(root, domain, records) != (retired, ranges):
            raise ContractError('reservations changed during creation')
    except (ContractError, OSError, UnicodeError) as exc:
        raise ContractError(f'partial creation at {directory}: {exc}; inspect manually') from exc
    return path
