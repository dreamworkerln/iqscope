# TODO_001 — финальная приёмка

Дата приёмки: 2026-12-16. Владелец: «хорошо, принимаем».
Точный кандидат: опубликованный clean `refs/heads/dev`, HEAD
`a30476f70bbed4ee6cb83f8bfe39dcb9a8d183e0`, push ID
`ede05922320c4067a5ca451ef1d3edaa`, publication
`d0f20a79f6b65424826149a1ba697d5c6f115de3fea6b43f06e043cbb1849cc6`.

## Final Standard CI

- Job ID `f18c48b3bf6344daa0f4072338efd1b9`, run ID
  `f052160f026247409843e55d512946d2`, worker `hatuncevk`.
- Profile `full`, revision
  `6b2330f7bf6cbdf51b2470fcb98bc4be87d41369be859f055c55285fc602f7b5`.
  Workflow `.github/workflows/ci.yml`, event `push`.
- Request SHA-256 `df5bf871ddb504a3bff71158afc911a8c3b5725e23d554b019b0d66f6b6cfb9f`.
- State PASS, exit 0, duration 219.492 s, finished 2026-12-15 18:08:26 UTC.
- Original result locator:
  `gdi/iqscope/ci/jobs/f18c48b3bf6344daa0f4072338efd1b9/result-6b40be660ab02022099fbb84004f124988e5ffe870c6d9bea306f48e8f1afe89.zip`
  (42880 bytes, SHA-256 in filename).
- Locally verified archive SHA-256, three artifact lengths and SHA-256,
  submission/result identity (HEAD, job, profile, publication, ref,
  repository, worker and request hash), and exact final-status bytes.
  Original local plan from the other agent is unavailable: no claim of
  `gdi agent ci result verified: true` for this job.
- Full build.log remains outside Git; SHA-256
  `e3df3b8fee8d28c734059a762ecf9cd7ae6aeaf8ab80af69ef6569c520d53b62`.

| Stage | Result |
| --- | --- |
| Environment | PASS |
| GCC | PASS, 169/169 |
| Clang | PASS, 169/169 |
| clang-format | PASS |
| clang-tidy | PASS |
| Cppcheck | PASS |
| Lizard | PASS, no thresholds exceeded |
| ASan/UBSan | PASS, 141/141 |
| TSan | PASS, 141/141 |

## Acceptance criteria

- AC-01 PASS: reviewed diff from original tested revision
  `76092b740de5c8d90aa0e85172963e4b99bbeb95` to accepted candidate for
  resource headers/sources/tests. Constants retain values, admission/RAII
  implementation unchanged, invalid accuracy rejection remains tested,
  bounded profiling checks and procfs checks preserved. Final Standard CI
  passes all original test counts.
- AC-02 PASS: original tidy and format diagnostics resolved; format stage
  PASS without warnings, tidy PASS. Standard CI configuration and analyzer
  configuration unchanged. Subsequent change from `09a5429` is formatting
  only in the accumulate expression (plus evidence checkpoint).
- AC-03 PASS: repeated [local compile and smoke recipe](LOCAL_SMOKE.md) on
  clean accepted HEAD on 2026-12-16, GCC and Clang both exit 0 with the
  documented warning flags. No local full CI claim.
- AC-04 PASS: exact published candidate passed full Standard CI above;
  all required checks accounted for. No hard TODO dependencies or mandatory
  independent review gate for this task.

## Scope and limitations

Earlier job `ce414d3822434e0db89e411dc994ac05` on same candidate failed
outside Standard CI when separate `.github/workflows/build-ubuntu-22.04.yml`
was selected too. Owner clarified missing Ubuntu 22.04 act image on worker.
Final submission explicitly selects `ci.yml`; separate Ubuntu binary build
is not verified. Do not equate this acceptance with that build or broader
ResourceBudget/Cache/Scheduler integration or independent P7 acceptance.
Prior CI evidence is preserved, not rewritten. Closure commit is documentation
only; accepted source SHA is the candidate above, not the closure SHA.
