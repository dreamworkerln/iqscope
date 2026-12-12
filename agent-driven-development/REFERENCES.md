# References and provenance of the approach

This template is a project-specific synthesis, not a normative external standard.
The following sources describe related practices:

- OpenAI, [Harness engineering: leveraging Codex in an agent-first world](https://openai.com/index/harness-engineering/) — small entry-point instructions and structured repository knowledge.
- Anthropic, [Effective context engineering for AI agents](https://www.anthropic.com/engineering/effective-context-engineering-for-ai-agents) — focused context and just-in-time retrieval.
- [arc42](https://arc42.org/) — architecture views and cross-cutting concepts.
- [C4 model](https://c4model.com/) — use levels of detail that add value.
- Michael Nygard, [Documenting Architecture Decisions](https://cognitect.com/blog/2011/11/15/documenting-architecture-decisions) — ADRs and supersession.
- [Diátaxis](https://diataxis.fr/) — distinction between documentation purposes.
- Gloaguen et al., [Evaluating AGENTS.md: Are Repository-Level Context Files Helpful for Coding Agents?](https://arxiv.org/abs/2602.11988) — empirical motivation for avoiding excessive automatically loaded instructions.

The L0–L4 naming, reusable gate, independent status axes, concrete directory tree,
migration map and navigation trials are local design choices. They are not
mandated by the sources. Test usefulness in real projects before claiming gains.

## Task and change management research (2026-12-12)

See [TASK_MANAGEMENT_DESIGN.md](TASK_MANAGEMENT_DESIGN.md) for the comparison,
Chatter source links, D11–D27 and local design choices. Related systems:

- [Backlog.md](https://github.com/MrLesk/Backlog.md): repository-native Markdown tasks, metadata, acceptance criteria and DoD.
- [OpenSpec](https://github.com/Fission-AI/OpenSpec): persistent specs and change records.
- [GitHub Spec Kit](https://github.com/github/spec-kit): specification, plan, tasks, consistency analysis.
- [Beads](https://github.com/gastownhall/beads): dependency graph and ready work.
- [TASKS.md](https://github.com/tasksmd/tasks.md): lightweight task records and external blockers.
- [git-bug](https://github.com/git-bug/git-bug): offline-first issue tracking.
- [GitHub Issues](https://docs.github.com/en/issues/tracking-your-work-with-issues/learning-about-issues/quickstart): external issue tracking and collaboration.

The research reviewed project documentation; no external tools were installed or
benchmarked. No mandatory dependency on these projects is proposed.
