"""Documented Markdown subset: ATX headings, fences, links, JSON sections."""
from dataclasses import dataclass
from pathlib import Path
import re
import stat
from urllib.parse import unquote, urlsplit

from common import ContractError, strict_object

FENCE = re.compile(r'^ {0,3}(\x60{3,}|~{3,})(.*)$')
HEADING = re.compile(r'^ {0,3}(#{1,6})[ \t]+(.*?)[ \t]*$')
# A title is a delimited token. Arbitrary trailing prose can contain links.
TITLE = r"""(?:"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\((?:\\.|[^()\\])*\))"""
OPTIONAL_TITLE = r'(?:[ \t]+' + TITLE + r')?[ \t]*'
# Simple paths may contain paired parentheses, e.g. result(2).md.
DESTINATION = r'(<[^>\n]+>|(?:[^\s()<>]|\([^\s()<>]*\))+)'
LINK_TAIL = re.compile(r'\([ \t]*' + DESTINATION + OPTIONAL_TITLE + r'\)')
REFERENCE_TAIL = re.compile(r':[ \t]*(<[^>\n]+>|[^\s<>]+)' + OPTIONAL_TITLE)
INLINE_START = re.compile(r'<!--|[\[\x60]')
BACKTICKS = re.compile(r'\x60+')
INDENT = re.compile(r' *')
LIST_MARKER = re.compile(r'(?:[-+*]|[0-9]{1,9}[.)])( +)(?=\S)')
QUOTE_MARKER = re.compile(r' {0,3}> ?')
THEMATIC_BREAK = re.compile(r'(?:- *){3,}|(?:\* *){3,}|(?:_ *){3,}')

COMMENT_OPEN = '<!--'
COMMENT_CLOSE = '-->'


@dataclass(frozen=True)
class InlineToken:
    kind: str
    start: int
    end: int
    label: str = ''
    destination: str = ''
    label_tokens: tuple = ()


def escaped(text, start):
    index = start
    while index and text[index - 1] == '\\':
        index -= 1
    return (start - index) % 2 != 0


def backtick_runs(text):
    """Map a backtick run to its end and the next equal-length run's end."""
    runs, next_end = {}, {}
    for match in reversed(list(BACKTICKS.finditer(text))):
        length = len(match.group())
        runs[match.start()] = (match.end(), next_end.get(length))
        next_end[length] = match.end()
    return runs


def comment_token(text, opening, content_start):
    close = text.find(COMMENT_CLOSE, content_start)
    if close < 0:
        return InlineToken('open_comment', opening, len(text))
    return InlineToken('comment', opening, close + len(COMMENT_CLOSE))


def literal_token(text, start, runs):
    if text.startswith(COMMENT_OPEN, start):
        return comment_token(text, start, start + len(COMMENT_OPEN))
    if start in runs:
        _, close = runs[start]
        if close is not None:
            return InlineToken('code', start, close)
    return None


def project(text, start, end, tokens, *, mask_code=False):
    """Project source spans without joining prose on opposite sides of a comment."""
    chunks = []
    position = start
    for token in tokens:
        if token.kind in ('comment', 'open_comment'):
            chunks.append(text[position:token.start])
            if start < token.start and token.end < end:
                chunks.append(' ')
            position = token.end
        elif mask_code and token.kind == 'code':
            chunks.extend((text[position:token.start], '\x01' * (token.end - token.start)))
            position = token.end
        elif token.label_tokens:
            chunks.append(text[position:token.start])
            chunks.append(project(text, token.start, token.end, token.label_tokens,
                                  mask_code=mask_code))
            position = token.end
    chunks.append(text[position:end])
    return ''.join(chunks)


def bracket_label(text, start, runs):
    """Find a label boundary and retain its comment and code spans."""
    parts = []
    pos = start + 1
    while pos < len(text):
        char = text[pos]
        if char == '\\' and pos + 1 < len(text):
            pos += 2
            continue
        if char == ']':
            return pos, tuple(parts)
        if char == '[':
            return None
        token = literal_token(text, pos, runs)
        if token is not None:
            parts.append(token)
            pos = token.end
        elif pos in runs:
            pos = runs[pos][0]
        else:
            pos += 1
    return None


def definition_token(text, start, runs):
    if text[start:start + 1] != '[':
        return None
    bracket = bracket_label(text, start, runs)
    if bracket is None:
        return None
    label_end, parts = bracket
    label = project(text, start + 1, label_end, parts)
    match = REFERENCE_TAIL.match(text, label_end + 1)
    if not label.strip() or match is None:
        return None
    end = match.end()
    # A definition may be followed by comments, but trailing prose makes
    # this an ordinary line. The title itself is opaque.
    tail = end
    while text.startswith(COMMENT_OPEN, tail):
        tail = comment_token(text, tail, tail + len(COMMENT_OPEN)).end
        while tail < len(text) and text[tail] in ' \t':
            tail += 1
    if tail == len(text):
        return InlineToken('definition', start, end, label, match[1], parts)
    return None


def scan_inline(text, in_comment=False, *, allow_definition=True):
    """Lex the supported inline syntax in source order.

    Bracket labels remain unresolved until document-wide definitions are known.
    A link tail or definition is opaque once recognized. Source spans are used
    for both projections and link extraction.
    """
    runs = backtick_runs(text)
    tokens = []
    position = 0
    if in_comment:
        token = comment_token(text, 0, 0)
        tokens.append(token)
        position = token.end
    if allow_definition:
        indent = 0
        while True:
            start = INDENT.match(text, position).end()
            indent += start - position
            if not text.startswith(COMMENT_OPEN, start):
                break
            token = comment_token(text, start, start + len(COMMENT_OPEN))
            tokens.append(token)
            position = token.end
        if indent <= 3:
            definition = definition_token(text, start, runs)
            if definition is not None:
                tokens.append(definition)
                position = definition.end

    while match := INLINE_START.search(text, position):
        start = match.start()
        position = runs[start][0] if start in runs else match.end()
        if escaped(text, start):
            continue
        token = literal_token(text, start, runs)
        if token is not None:
            tokens.append(token)
            position = token.end
            continue
        if text[start] != '[':
            continue
        bracket = bracket_label(text, start, runs)
        if bracket is None:
            continue
        end, parts = bracket
        label = project(text, start + 1, end, parts)
        image = start > 0 and text[start - 1] == '!' and not escaped(text, start - 1)
        tail = LINK_TAIL.match(text, end + 1)
        if tail is not None:
            position = tail.end()
            tokens.append(InlineToken('image' if image else 'link', start, position,
                                      label, tail[1], parts))
        else:
            position = end + 1
            tokens.append(InlineToken('image_label' if image else 'label', start, position,
                                      label, label_tokens=parts))
    return tokens


def reference_key(label):
    return ' '.join(label.split()).casefold()


def link_uses(text, tokens, definitions):
    """Resolve reference labels without re-lexing projected prose."""
    index = 0
    while index < len(tokens):
        token = tokens[index]
        index += 1
        if token.kind == 'link':
            yield token.start, token.end, token.label, token.destination
        elif token.kind in ('label', 'image_label'):
            following = tokens[index] if index < len(tokens) else None
            paired = (following is not None and following.start == token.end
                      and following.kind in ('label', 'link'))
            label = (following.label or token.label) if paired else token.label
            raw = definitions.get(reference_key(label))
            if raw is None:
                continue
            if paired:
                index += 1
            elif text[token.end:token.end + 1] == '(':
                continue
            if token.kind == 'label':
                end = following.end if paired else token.end
                yield token.start, end, token.label, raw


@dataclass(frozen=True)
class Heading:
    line: int
    level: int
    title: str


@dataclass(frozen=True)
class Fence:
    start: int
    end: int
    info: str
    content: str


class BlockIndentation:
    """Distinguish indented code from prose and simple list continuations."""

    def __init__(self):
        self.list_columns = []
        self.quote_depth = 0
        self.paragraph = False
        self.code = False

    def is_code(self, line):
        text = line.expandtabs(4)
        depth = 0
        while marker := QUOTE_MARKER.match(text):
            depth += 1
            text = text[marker.end():]
        if depth != self.quote_depth:
            self.quote_depth = depth
            self.list_columns.clear()
            self.paragraph = self.code = False
        body = text.lstrip(' ')
        if not body:
            self.paragraph = False
            return False

        indent = len(text) - len(body)
        while self.list_columns and indent < self.list_columns[-1]:
            self.list_columns.pop()
        container = self.list_columns[-1] if self.list_columns else 0
        self.code = indent - container >= 4 and (self.code or not self.paragraph)
        if self.code:
            return True

        marker = LIST_MARKER.match(body)
        if marker and indent - container < 4 and not THEMATIC_BREAK.fullmatch(body):
            padding = len(marker[1])
            width = marker.end() if padding <= 4 else marker.start(1) + 1
            self.list_columns.append(indent + width)
            self.code = padding > 4
            body = body[marker.end():]
        self.paragraph = not (HEADING.match(body) or FENCE.match(body) or body.startswith('|')
                              or THEMATIC_BREAK.fullmatch(body))
        return self.code


class Markdown:
    def __init__(self, content):
        self.lines = content.splitlines()
        self.headings = []
        self.fences = []
        self.visible = []
        self.prose = []  # outside fences/comments, retaining inline code
        self._inline = []
        self.unclosed_fence = None
        active = None
        comment = False
        indentation = BlockIndentation()
        for line_no, line in enumerate(self.lines, 1):
            marker = FENCE.match(line)
            if active:
                start, token, info, body = active
                if (marker and marker[1][0] == token[0]
                        and len(marker[1]) >= len(token) and not marker[2].strip()):
                    self.fences.append(Fence(start, line_no, info, '\n'.join(body)))
                    active = None
                else:
                    body.append(line)
                continue
            if not comment and indentation.is_code(line):
                continue
            tokens = scan_inline(line, comment)
            comment = bool(tokens and tokens[-1].kind == 'open_comment')
            remainder = project(line, 0, len(line), tokens)
            marker = FENCE.match(remainder)
            if marker and not (marker[1][0] == '\x60' and '\x60' in marker[2]):
                active = (line_no, marker[1], marker[2].strip(), [])
                indentation.paragraph = False
                continue
            if not remainder.strip():
                indentation.paragraph = False
            heading = HEADING.match(remainder)
            if heading:
                title = re.sub(r'[ \t]+#+[ \t]*$', '', heading[2]).strip()
                self.headings.append(Heading(line_no, len(heading[1]), title))
            self.prose.append((line_no, remainder))
            self.visible.append((line_no, project(line, 0, len(line), tokens, mask_code=True)))
            self._inline.append((line_no, line, tokens))
        if active:
            self.unclosed_fence = active[0]

    def section(self, title, level=2):
        matches = [h for h in self.headings if h.level == level and h.title == title]
        if len(matches) != 1:
            raise ContractError(f'expected exactly one section {"#" * level} {title}')
        head = matches[0]
        end = next((h.line for h in self.headings
                    if h.line > head.line and h.level <= level), len(self.lines) + 1)
        return head.line, end

    def json_section(self, title, level=2):
        start, end = self.section(title, level)
        if self.unclosed_fence is not None and start < self.unclosed_fence < end:
            raise ContractError(f'{title}: unclosed fence')
        blocks = [b for b in self.fences if start < b.start < end]
        if len(blocks) != 1 or blocks[0].info != 'json' or blocks[0].end >= end:
            raise ContractError(f'{title}: expected one fenced json object')
        try:
            return strict_object(blocks[0].content)
        except ContractError as exc:
            raise ContractError(f'{title}:{blocks[0].start}: {exc}') from exc

    def metadata(self):
        if (len(self.headings) < 2 or self.headings[0].level != 1
                or self.headings[1].level != 2 or self.headings[1].title != 'Metadata'
                or sum(h.level == 1 for h in self.headings) != 1
                or any(line.strip() for line in self.lines[:self.headings[0].line - 1])
                or any(line.strip() for line in self.lines[self.headings[0].line:
                                                           self.headings[1].line - 1])):
            raise ContractError('record must begin with H1 and ## Metadata')
        return self.json_section('Metadata')

    def reference_definitions(self):
        for line, _, tokens in self._inline:
            for token in tokens:
                if token.kind == 'definition':
                    yield line, reference_key(token.label), token.destination

    def link_uses(self):
        """Actual link usage lines, not the positions of their definitions."""
        definitions = {}
        for _, key, raw in self.reference_definitions():
            definitions.setdefault(key, raw)
        for line, text, tokens in self._inline:
            for _, _, _, raw in link_uses(text, tokens, definitions):
                yield line, raw

    def destinations(self):
        # Documentation checks also validate definitions, even unused ones.
        yield from self.link_uses()
        for line, _, raw in self.reference_definitions():
            yield line, raw

    def heading_anchors(self):
        used = set()
        definitions = {}
        for _, key, raw in self.reference_definitions():
            definitions.setdefault(key, raw)
        for heading in self.headings:
            # This is a documented subset, not a GitHub renderer.
            title = heading.title
            for begin, end, label, _ in sorted(link_uses(title, scan_inline(title, allow_definition=False), definitions), reverse=True):
                title = title[:begin] + label + title[end:]
            slug = re.sub(r'[^\w\s-]', '', title.lower())
            slug = re.sub(r'\s+', '-', slug.strip())
            if not slug:
                continue
            candidate = slug
            number = 1
            while candidate in used:
                candidate = f'{slug}-{number}'
                number += 1
            used.add(candidate)
            yield heading, candidate

    def anchors(self):
        return {slug for _, slug in self.heading_anchors()}


def visible_lines(content):
    yield from Markdown(content).visible


def local_link_candidate(source, raw):
    """Decode the local destination without asserting filesystem availability."""
    url = raw.strip('<>')
    if re.match(r'^[A-Za-z]:', url) or url.startswith(('\\\\', '/')) and not url.startswith('//'):
        raise ContractError('absolute local path is not portable')
    try:
        parsed = urlsplit(url)
        if parsed.scheme or parsed.netloc:
            return None, ''
        path = unquote(parsed.path, errors='strict')
        fragment = unquote(parsed.fragment, errors='strict')
        if '\x00' in path or '\\' in path or path.startswith('/') or re.match(r'^[A-Za-z]:', path):
            raise ContractError('absolute or nonportable local path')
        if not path and not fragment:
            return None, ''
        return (source.parent / path if path else source), fragment
    except (UnicodeError, RuntimeError) as exc:
        raise ContractError(f'invalid local link: {exc}') from exc


def local_link(root, source, raw, *, reject_symlinks=False, prospective=None,
               directory_index=True):
    """Resolve ordinary local paths, including same-document fragments.

    Return (target, fragment); remote URLs are (None, ''). Root containment
    applies after percent decoding and symlink resolution.
    """
    try:
        unresolved, fragment = local_link_candidate(source, raw)
        if unresolved is None:
            return None, ''
        if reject_symlinks:
            # Check before resolve erases symlink components, including aliases
            # inside root. Relative parent traversal is allowed within root.
            for component in (*reversed(unresolved.parents), unresolved):
                if component.is_symlink():
                    raise ContractError(f'{component}: symlink is not a managed path')
        target = unresolved.resolve()
        if not target.is_relative_to(root):
            raise ContractError('link escapes project root')
        # stat distinguishes a missing path from unavailable access.
        try:
            mode = target.stat().st_mode
        except (FileNotFoundError, NotADirectoryError) as exc:
            if directory_index and target == prospective:
                return target, fragment
            raise ContractError('missing target') from exc
        if not directory_index and not stat.S_ISREG(mode):
            raise ContractError('expected regular file')
        if directory_index and stat.S_ISDIR(mode) and (target / 'README.md').is_file():
            readme = target / 'README.md'
            if reject_symlinks and readme.is_symlink():
                raise ContractError(f'{readme}: symlink is not a managed path')
            target = readme.resolve()
            if not target.is_relative_to(root):
                raise ContractError('link escapes project root')
        return target, fragment
    except (UnicodeError, RuntimeError) as exc:
        raise ContractError(f'invalid local link: {exc}') from exc


def local_destination(root, source, raw):
    return local_link(root, source, raw)[0]


def supported_anchor(fragment):
    return bool(re.fullmatch(r'[\w-]+', fragment))
