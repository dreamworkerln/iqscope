"""Smoke and negative tests of the portable documentation checker."""
import importlib.util
from pathlib import Path
import shutil
import tempfile
import unittest

TEMPLATE = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('check_docs', TEMPLATE / 'starter/tools/check_docs.py')
checker = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(checker)


class CheckDocsTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / 'project'
        shutil.copytree(TEMPLATE / 'starter', self.root)

    def write(self, name, content):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding='utf-8')

    def append(self, name, content):
        path = self.root / name
        self.write(name, path.read_text(encoding='utf-8') + '\n' + content)

    def errors(self):
        return checker.check(self.root)[0]

    def test_starter(self):
        self.assertEqual(self.errors(), [])

    def test_broken_and_orphan(self):
        self.write('docs/orphan.md', '# Not indexed')
        self.append('docs/README.md', '[source](../src/missing.cpp)')
        errors = self.errors()
        self.assertTrue(any('missing target' in item for item in errors))
        self.assertTrue(any('orphan.md: unreachable' in item for item in errors))

    def test_links_and_fences(self):
        self.write('src/my file.cpp', '// example')
        self.append('docs/README.md', '[source](../src/my%20file.cpp)\n\n```md\n[x](missing.md)\n```\n`[x](missing.md)`\n[x]: ../src/my%20file.cpp')
        self.assertEqual(self.errors(), [])

    def test_status_fields(self):
        self.write('docs/architecture/systems/CACHE.md', '# Cache\n- Design: Accepted\n- Implementation: Partial\n- Verification: Bad')
        self.append('docs/architecture/SYSTEM_MAP.md', '[Cache](systems/CACHE.md)')
        self.assertTrue(any('invalid Verification' in item for item in self.errors()))
        self.write('docs/architecture/systems/CACHE.md', '# Cache\n- Design: Accepted\n- Implementation: Partial\n- Verification: Not tested')
        self.assertEqual(self.errors(), [])

    def test_adr_duplicate_and_supersession(self):
        self.write('docs/adr/ADR-001-old.md', '# Old\n- Status: Superseded\n- Superseded by: none')
        self.write('docs/adr/ADR-01-new.md', '# New\n- Status: Accepted')
        self.append('docs/adr/README.md', '[Old](ADR-001-old.md)\n[New](ADR-01-new.md)')
        errors = self.errors()
        self.assertTrue(any('duplicate ADR ID' in item for item in errors))
        self.assertTrue(any('replacement ADR link' in item for item in errors))
        (self.root / 'docs/adr/ADR-01-new.md').rename(self.root / 'docs/adr/ADR-002-new.md')
        self.write('docs/adr/README.md', '[Old](ADR-001-old.md)\n[New](ADR-002-new.md)')
        self.write('docs/adr/ADR-001-old.md', '# Old\n- Status: Superseded\n- Superseded by: [New](ADR-002-new.md)')
        self.assertEqual(self.errors(), [])

    def test_agents_warning(self):
        self.append('AGENTS.md', 'x' * 11000)
        errors, warnings, _ = checker.check(self.root)
        self.assertEqual(errors, [])
        self.assertTrue(warnings)

    def test_escape_and_missing_entry(self):
        self.append('docs/README.md', '[escape](../../outside.md)')
        (self.root / 'ROADMAP.md').unlink()
        errors = self.errors()
        self.assertTrue(any('escapes project root' in item for item in errors))
        self.assertTrue(any('ROADMAP.md: missing entry' in item for item in errors))


if __name__ == '__main__':
    unittest.main()
