# Local compile and targeted smoke — 2026-12-15

Target: `dev`, base `84eaec93988237ab6f31cd7b5b6be53f3fc35dec`, dirty candidate.
SHA-256 of `git diff --binary -- include/iqscope/resources src/core/resources tests/unit/resources`:
`6fd6af8670e5646803253d735a8a064b857f25cf1fcce50314a4c77756496980`.
The candidate source and tests are retained in the implementing Git commit;
this result does not identify the entire tree as a clean tested revision.

Recipe: [local_smoke.cpp](../experiments/local_smoke.cpp), SHA-256
`f49d1eb0073af360f0f57c53f9ec78fb568f19d08edd7167f776aeb65dd483fa`.
Executed the same bytes from the external temporary exchange directory
`/mnt/data/exchange/iqscope/TODO_001/local-smoke/` (binaries not retained in Git).
Equivalent command from checkout root:

```sh
for CXX in g++ clang++; do
  "$CXX" -std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror -pthread -Iinclude \
    src/core/resources/ResourceBudget.cpp src/core/resources/ProcessMemoryStats.cpp \
    todos/TODO_001_RESOURCE_BUDGET_CI/experiments/local_smoke.cpp -o "/tmp/iqscope-smoke-${CXX}" || exit 1
  "/tmp/iqscope-smoke-${CXX}" || exit 1
done
```

| Check | Result |
| --- | --- |
| GCC 14.2.0 compile + standalone smoke | PASS, exit 0 |
| Clang 17.0.0 compile + standalone smoke | PASS, exit 0 |
| `git diff --check` | PASS |

Scope: constant values and enum bases (compile-time assertions), overflow,
reservation admission/invalid accuracy, counters and release, optional
profiling bounded to 256 and ordered quantiles, named procfs input mapping,
valid/invalid/absent fields. No timing or concurrency acceptance claim.

Limitations: real GoogleTest, FFTW3F, Qt SDK, clang-format, clang-tidy,
Cppcheck and Lizard absent locally. No full CMake/CTest, static analysis,
sanitation stages or external CI executed. Smoke does not replace these.
