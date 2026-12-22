# Сравнение Cppcheck 2.13.0 и 2.23.0

Эксперимент от 2026-12-22. Оба прогона читали один архив рабочего дерева
`dev` поверх `8087ce07a78a7adee4928bb519e46bda78216ed9` с незакоммиченными
правками. SHA-256 архива
`f40fb852a3a6ea096f34fb2359b219d86dc7109fe466d7e5835e3fc387db8edf`.

Образы `iqscope-ci:2` и `iqscope-ci:cppcheck-2.23.0-test` использовали
Ubuntu 24.04.4 LTS и GCC 13.3.0. Каждый запуск анализировал 95 компонентов
базы компиляции отдельным этапом `ci/run_local_ci.sh --stage cppcheck`
с пустым кэшем. Для сопоставления использованы относительный путь, строка
и ID проверки. Код выхода обеих версий — 1.

| ID | Только 2.13.0 | Обе версии | Только 2.23.0 |
| --- | ---: | ---: | ---: |
| `constParameterReference` | 1 | 0 | 0 |
| `constStatement` | 1 | 0 | 0 |
| `funcArgNamesDifferentUnnamed` | 0 | 0 | 2 |
| `knownConditionTrueFalse` | 3 | 8 | 0 |
| `passedByValue` | 0 | 0 | 4 |
| `redundantInitialization` | 0 | 0 | 1 |
| `shadowFunction` | 6 | 0 | 10 |
| `uninitMemberVarNoCtor` | 0 | 0 | 55 |
| `unusedStructMember` | 3 | 0 | 0 |
| `useStlAlgorithm` | 0 | 6 | 0 |
| `variableScope` | 0 | 0 | 1 |
| **Всего** | **14** | **14** | **73** |

## Диагностики по файлам и строкам

### Только в 2.13.0

- `constParameterReference` — `src/app/BenchmarkCore.cpp` (35).
- `constStatement` — `src/app/StftPrefetch.cpp` (100).
- `knownConditionTrueFalse` — `src/app/main.cpp` (698, 706, 1118).
- `shadowFunction` — `src/app/StftTilePipeline.cpp` (193, 345, 377, 400, 441, 506).
- `unusedStructMember` — `src/app/Technodrama.cpp` (28, 29), `src/core/io/IqSynthesizer.cpp` (46).

### Только в 2.23.0

- `funcArgNamesDifferentUnnamed` — `src/app/FullSpanPrototype.hpp` (37), `src/core/fft/FftContextPool.cpp` (99).
- `passedByValue` — `src/app/TaskScheduler.cpp` (581), `src/core/fft/StftLod.cpp` (59), `src/core/io/IqSynthesizer.cpp` (49, 111).
- `redundantInitialization` — `tests/unit/resources/ResourceBudgetTest.cpp` (96).
- `shadowFunction` — `src/app/SpectrogramPrototype.cpp` (264, 527, 923, 993, 1985), `src/app/WaveformPrototype.cpp` (348), `src/core/logging/Logger.cpp` (170), `src/core/resources/ResourceBudget.cpp` (179, 192, 208).
- `uninitMemberVarNoCtor` — `include/iqscope/Version.hpp` (15, 25, 26), `include/iqscope/cache/TypedCache.hpp` (277), `include/iqscope/fft/FftContextPool.hpp` (43), `include/iqscope/fft/SelectionFft.hpp` (15), `include/iqscope/fft/SpectrumResult.hpp` (34), `include/iqscope/fft/StftEngine.hpp` (49, 52), `include/iqscope/fft/StftTile.hpp` (9, 10, 11, 20, 21, 22, 25, 26, 27, 29, 30), `include/iqscope/io/IqWaveform.hpp` (17, 18), `src/app/BenchmarkRunner.hpp` (61, 62, 67, 75), `src/app/SpectrogramPrototype.cpp` (95, 102, 108, 110, 855, 856, 1825, 1826, 1827), `src/app/StftPrefetch.hpp` (19, 20, 21, 22), `src/app/StftTilePipeline.cpp` (395, 396), `src/app/TaskScheduler.cpp` (64), `src/app/TaskScheduler.hpp` (19, 33, 34, 45), `src/app/ViewerCompute.hpp` (13, 15, 16, 17), `src/app/WaveformTiles.hpp` (63, 72, 73), `src/core/fft/FftContextPool.cpp` (152), `tests/unit/resources/ResourceBudgetTest.cpp` (248).
- `variableScope` — `src/app/TaskScheduler.cpp` (223).

### В обеих версиях

- `knownConditionTrueFalse` — `src/app/main.cpp` (600, 605, 611, 617, 624, 824, 847, 871).
- `useStlAlgorithm` — `src/app/BenchmarkDialog.cpp` (137, 140, 143), `src/app/BenchmarkReport.cpp` (407, 436, 441).
