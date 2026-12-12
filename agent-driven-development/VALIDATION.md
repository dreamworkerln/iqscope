# Validation of the template and its adoption

## Mechanical check

From the template root:

```sh
python3 starter/tools/check_docs.py --root starter
python3 -m unittest discover -s tests -v
```

After migration use `python3 tools/check_docs.py --root .` in the target project.
The checker is Python 3.9+ standard library only. It checks root entry points,
local Markdown link destinations (including source paths), reachability of
Markdown files under docs/ from the entry points, unique numeric ADR IDs,
ADR metadata/status and superseded replacement links, and structured L2/L3
status fields. It warns for a large root AGENTS. It does not modify any files.

Scope: inline Markdown links and reference definitions, excluding fenced code
and inline code; relative paths/URL escapes supported. Link targets must exist;
heading fragments, raw HTML links, GitHub-specific slug rules, arbitrary Markdown
extensions and external URL availability are **not** validated. A linked directory
with README.md is treated as navigation to that README. Only root entry documents
and docs/**/*.md are scanned; sources are checked as link targets, not parsed.
Index README files are exempt from component metadata checks. Missing fields are
errors for files in systems/, specifications/, contracts/ and ADR records;
non-normative material belongs in other directories. These checks are a starter
policy, not a general Markdown parser or proof of architecture correctness.

## Manual acceptance

- Check all migrated source sections against migration map; preserve decisions,
  formulas, numerical values, safety and approval rules.
- Check owner and boundaries against actual source/test paths; check independent
  Design, Implementation, Verification statuses against scope and evidence.
- Read a few real tasks through L0→L1→relevant L2/L3→L4; record exact files and
  bytes/lines, what was found, gaps and comparison with previous workflow.
- Check that reuse gate prevents duplicate components and is not a blanket
  prohibition of legitimate independent mechanisms.
- Verify only permitted files changed, original ref/history is preserved, and
  publication/CI claims have actual evidence. Do not integrate checker into
  required CI without the project's approval.

A successful checker run on the starter is only a template smoke test. Successful
migration and practical usefulness in a real project remain separate acceptance.
