# TODO_001 — first Standard CI retry

2026-12-15; clean published ref `refs/heads/dev`, HEAD
`5db68d93b62b54db8c69c1c630eda9a3939dd44c`, job
`0664671adec54c5d9f01f5dd0a4febfe`, run `eee7e7a8aa49468a9be556e99fc7653c`,
worker `hatuncevk`, profile `full`, revision
`6b2330f7bf6cbdf51b2470fcb98bc4be87d41369be859f055c55285fc602f7b5`.
Publication `f6c5878cd2c2d9957ca0c1dff8a11e652f7f77f838e80aa37ba90e9984affc7c`.
Workflow `ci.yml`, event `push`; original locator:
`gdi/iqscope/ci/jobs/0664671adec54c5d9f01f5dd0a4febfe/result-b666fb2b6435a9b2ad18046409908ee57bfa66aade6e30168019b92120ad181d.zip`
(22241 bytes, SHA-256 in filename). GDI result verified; FAIL, exit 1,
github-actions, 192.838 s. Full log outside Git, SHA-256
`c3bf1c4030788c08d25edb0ecf4b07019edc9b367d309cf82445d4e973138534`.

- Environment PASS, GCC PASS 169/169, Clang PASS 169/169.
- clang-format PASS, clang-tidy PASS; original diagnostics no longer block.
- Cppcheck FAIL: `tests/unit/resources/ResourceBudgetTest.cpp:361:25`,
  `useStlAlgorithm` on `sum += usage.bytes`.
- Lizard, ASan/UBSan, TSan NOT RUN. AC-04 not satisfied.

Owner approved replacing the loop in
`ConcurrentResizeAndReleaseMaintainAccounting` with `std::accumulate`, initial
value `std::size_t{0}`, preserving the accounting checks, and submitting a new
full CI after publication. No configuration changes or suppressions.

Local follow-up sanity: extracted the changed concurrency test into a standalone
translation unit (same includes except GoogleTest replaced by `<cassert>`,
`TEST` replaced by `main`, three final expectations replaced by equivalent
assertions). Built with GCC and Clang using `-std=c++20 -Wall -Wextra -Wpedantic
-Wconversion -Wsign-conversion -Werror -pthread -Iinclude`, linking
`src/core/resources/ResourceBudget.cpp`. Both runs exited 0. This is not
GoogleTest, sanitizer or static-analysis evidence for the new candidate.
