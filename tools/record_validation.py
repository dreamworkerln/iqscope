"""Shared structural validation and presentation for TODO and REVIEW."""
import re

from common import ContractError, fields, nonempty_string, valid_date
from record_support import id_number
from markdown_support import Markdown, local_link

FINDING = re.compile(r'(REVIEW_[0-9]{3,})/(F[0-9]{3,})\Z')


FINDING_LABELS = ('Location', 'Governing Contract', 'Failure Scenario', 'Impact', 'Evidence', 'Acceptance Criteria')
FIELD = re.compile(r'^\s*\*\*(' + '|'.join(FINDING_LABELS) + r')(?::\*\*|\*\*:)\s*(.*)$')


def finding_fields(md, start, end):
    """Yield label, first line, first-line value and exclusive stop."""
    pending = None
    for number, line in md.prose:
        if start < number < end:
            match = FIELD.match(line)
            if match:
                if pending:
                    yield (*pending, number)
                pending = (match[1], number, match[2])
    if pending:
        yield (*pending, end)


def require(condition, message):
    if not condition:
        raise ContractError(message)


def string(value, label):
    require(nonempty_string(value), f'{label}: expected nonempty string')


def enum(value, allowed, label):
    require(isinstance(value, str) and value in allowed, f'{label}: invalid value {value!r}')


def unique_strings(value, label):
    require(isinstance(value, list), f'{label}: expected array')
    for item in value:
        string(item, label)
    require(len(value) == len(set(value)), f'{label}: duplicate value')
    return value


def ids(value, domain, label):
    for item in unique_strings(value, label):
        id_number(domain, item)
    return value


def local_number(value, prefix, width=3):
    require(isinstance(value, str) and re.fullmatch(re.escape(prefix) + r'[0-9]+', value),
            f'{value}: invalid {prefix} identity')
    n = int(value[len(prefix):])
    require(n > 0 and value == f'{prefix}{n:0{width}d}', f'{value}: noncanonical identity')
    return n


def finding_ref(value):
    m = FINDING.fullmatch(value) if isinstance(value, str) else None
    require(m is not None, f'{value}: expected REVIEW-ID/F-ID')
    id_number('REVIEW', m[1])
    local_number(m[2], 'F')
    return m[1], m[2]


def reason_since(value):
    fields(value, ('reason', 'since'))
    string(value['reason'], 'reason')
    require(valid_date(value['since']), 'since: invalid date')


def section_lines(md, name, optional=False, include_inline=False):
    if optional and not any(h.level == 2 and h.title == name for h in md.headings):
        return []
    start, end = md.section(name)
    return [(n, line) for n, line in (md.prose if include_inline else md.visible) if start < n < end]


def body_section(md, name):
    lines = section_lines(md, name, include_inline=True)
    require(any(line.strip() for _, line in lines), f'{name}: empty section')
    return lines


def graph_errors(graph):
    """Iterative DFS, with concrete cycle edges; reusable for review history."""
    errors, colors = [], {}
    for node, targets in graph.items():
        for target in targets:
            if target not in graph:
                errors.append(f'{node}: missing referenced ID {target}')
    for start in graph:
        if colors.get(start):
            continue
        colors[start] = 1
        chain = [start]
        stack = [(start, iter(graph[start]))]
        while stack:
            node, children = stack[-1]
            target = next(children, None)
            if target is None:
                stack.pop()
                chain.pop()
                colors[node] = 2
            elif target not in graph or colors.get(target) == 2:
                continue
            elif colors.get(target) == 1:
                errors.append('cycle: ' + ' -> '.join(chain[chain.index(target):] + [target]))
            else:
                colors[target] = 1
                chain.append(target)
                stack.append((target, iter(graph[target])))
    return errors


def cell(value):
    value = value.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
    return re.sub(r'([\\|\[\]()*_`])', r'\\\1', value)


def search_details(store, record, query):
    # Only linked Markdown inside this record's directory; not arbitrary source
    # trees, other records, raw data or external journals.
    todo = [record.path]
    seen = set()
    while todo:
        path = todo.pop()
        if path in seen:
            continue
        seen.add(path)
        content = store.read(path)
        if query in content.casefold() or query in path.name.casefold():
            yield path
        for _, raw in Markdown(content).link_uses():
            try:
                target, _ = local_link(store.root, path, raw)
                if target and target.is_relative_to(record.path.parent) and target.suffix.lower() == '.md' and target.is_file():
                    todo.append(target)
            except (ValueError, OSError):
                continue


