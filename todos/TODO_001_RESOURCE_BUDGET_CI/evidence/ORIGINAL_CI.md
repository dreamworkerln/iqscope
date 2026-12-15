# TODO_001 — imported original CI diagnosis

Date: 2026-12-15. Original run 2026-12-12; job `d80a4f3d39a74306acfa966af2caad81`, run `657ef8d1d8b44aa089c6cb04c150eb40`, worker `hatuncevk`, profile `full`, ref `refs/heads/master`, commit `76092b740de5c8d90aa0e85172963e4b99bbeb95`, publication `e6300cff2a25322dd45a95b7e99c2856a0788b091e8baf759b54dc37d4211f11`.

Original locator: `gdi/iqscope/ci/jobs/d80a4f3d39a74306acfa966af2caad81/result-37e32d91ab3969a6f0e398369aeba76a9a61b6ce5cc222f7b4d80fa28567d6c7.zip` (24612 bytes). Archive SHA-256 matches filename, ZIP CRC check successful, all three declared artifacts match size/hash; result and final-status agree. No original prepared plan available: independent local content checks, not `gdi agent ci result` verification. Result FAIL, exit 1, github-actions, 328.3277 s.

- environment PASS; GCC PASS (169/169); Clang PASS (169/169).
- format WARNING (non-blocking, one location, ResourceBudget.hpp:18:79).
- tidy FAIL (exit 123): 15 distinct locations, excluding format; duplicate diagnostics removed.
  - `ResourceBudget.hpp:12–15` four implicit widening diagnostics.
  - `ResourceBudget.hpp:21–23` three enum-size diagnostics.
  - `ProcessMemoryStats.cpp:81:49` two easily swappable `istream&` parameters (one diagnostic).
  - `ResourceBudgetTest.cpp:57:60` analyzer EnumCastOutOfRange for deliberate invalid accuracy value 42.
  - `ResourceBudgetTest.cpp:290–293` six unchecked optional diagnostics.
- cppcheck, complexity, ASan/UBSan, TSan: no results in imported log. Do not claim PASS.

Current dev at diagnosis: `84eaec93988237ab6f31cd7b5b6be53f3fc35dec`. `git diff --name-only 76092b740de5c8d90aa0e85172963e4b99bbeb95 HEAD -- include/iqscope/resources src/core/resources tests/unit/resources .clang-format .clang-tidy .github/workflows/ci.yml ci CMakeLists.txt` empty. Diagnostics remain applicable to unchanged relevant files, not a new CI result.

