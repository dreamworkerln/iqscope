# Состояние IQScope

Ветка `dev` — пилот P7, документация и инструменты.
Исходный `master`: `2f7a797d21a5edbb207d7bce93dae177fb9cacfa`.
Базовый перенос P7/1: `3973aee2ed9815966bf6810f4efd91bb9320e100`. Общие инструменты обновлены из `a04b3ec747400ad74f49df43b9fb33e2f6fc879c` по итогам парного ИАР. Точный checkout: `git rev-parse HEAD`. [Перенос P7/1](docs/migration/P7.md#переход-на-p71-architecture-coverage).

## Active Work

[TODO_001](todos/TODO_001_RESOURCE_BUDGET_CI/TODO.md) принят владельцем
2026-12-16 и закрыт (CLOSED / PASS). [Финальная приёмка](todos/TODO_001_RESOURCE_BUDGET_CI/evidence/ACCEPTANCE.md):
Standard CI `full`, job `f18c48b3bf6344daa0f4072338efd1b9`, PASS без
format-замечаний, кандидат `a30476f70bbed4ee6cb83f8bfe39dcb9a8d183e0`.
Отдельная Ubuntu 22.04 binary build не подтверждена; это не gate TODO_001.
Независимая приёмка P7 остаётся открытой: [карта и проверки](docs/migration/P7.md).

[TODO_002](todos/TODO_002_BUILD_INFO/TODO.md) принят владельцем 2026-12-18
и закрыт (CLOSED / PASS). BuildInfo проверен на `8181c7f19d6a221a67a36cf76039dda94f5f8b06`.
[Локальные проверки](todos/TODO_002_BUILD_INFO/evidence/LOCAL.md).
По IQ-01 дополнены [архитектурная оценка и связь с ADR-027](todos/TODO_002_BUILD_INFO/TODO.md#architecture-coverage). Исходная приёмка сохранена.

[TODO_003 — базовый GUI](todos/TODO_003_BASE_GUI/TODO.md) содержит базовую панель Performance Monitor.
[Smoke панели на Ubuntu 22.04 Release](todos/TODO_003_BASE_GUI/TODO.md#проверка-базовой-панели)
прошёл для `639ee0c`. Приёмка владельцем открыта.
По заданию владельца добавлено меню Help → About IQScope с данными
BuildInfo. Release `2437598` собран в Ubuntu 22.04 и прошёл offscreen
smoke на хосте: запущено действие меню, окно найдено и отображаемый Git SHA
сверен с BuildInfo. Полный CI для этого изменения не запускался.

[TODO_004 — SystemInfo](todos/TODO_004_SYSTEM_INFO/TODO.md) реализован в
согласованном объёме. Help → System Information… показывает окружение и
позволяет скопировать сводку. Тесты не запускались.

[TODO_005 — диалог Benchmark](todos/TODO_005_BENCHMARK_DIALOG/TODO.md)
реализован. Help → Benchmark… открывает окно с профилями и списком сценариев.

[TODO_006 — BenchmarkRunner](todos/TODO_006_BENCHMARK_RUNNER/TODO.md)
реализует первый запуск Quick ResourceBudget с отменой и локальным отчётом.
Тесты и CI не запускались.

[Прототип I/Q-синтезатора](todos/TODO_009_IQ_SYNTHESIZER_PROTOTYPE/TODO.md)
реализован для тона и ЛЧМ с программными настройками и выдачей блоков в память.

[FFT/STFT Benchmark](todos/TODO_008_BENCHMARK_FFT_STFT/TODO.md) реализован
в профиле Quick, на входе программный I/Q-синтезатор. Тесты и CI не запускались.

[ResourceBudget Contention](todos/TODO_010_BENCHMARK_RESOURCE_CONTENTION/TODO.md)
реализован в Quick. Отчёт сравнивает 1, 2 и 4 потока на общем бюджете.
Приложение, тесты и CI не запускались.

[TODO_011 — Typed Cache](todos/TODO_011_TYPED_CACHE/TODO.md) реализован.
В Quick добавлены Cache/LRU, IQ File I/O и Qt Event Loop. В Benchmark
есть Select All и Clear Selection, при открытии сценарии не выбраны.
Приложение, тесты и CI не запускались.

[TODO_012](todos/TODO_012_STFT_TILE_SCHEDULING/TODO.md) реализует STFT-тайлы,
FftContextPool и TaskScheduler. Сквозной путь доступен в Quick как
Scheduled STFT Tiles. Тесты и CI не запускались.

[TODO_013 — InFlightRegistry](todos/TODO_013_STFT_INFLIGHT/TODO.md) реализован
для STFT. Независимые подписки объединяются в физический расчёт.
В Quick добавлен STFT Deduplication. Приложение, тесты и CI не запускались.

[TODO_014 — STFT prefetch и LOD](todos/TODO_014_STFT_PREFETCH_LOD/TODO.md)
добавляет направленную предвыборку и Exact/Sparse, а также сценарий Quick.
Интеграция Viewer и полная диагностика ожидают следующих инкрементов.

[TODO_015 — диагностика STFT](todos/TODO_015_STFT_MONITOR/TODO.md)
подключает вкладки Scheduler и Prefetch / LOD к задачам Quick Benchmark.

[TODO_016 — штатное завершение](todos/TODO_016_BACKGROUND_SHUTDOWN/TODO.md)
подключает отмену Benchmark и остановку отбора метрик при закрытии окна.

[TODO_017 — спектрограмма Viewer](todos/TODO_017_SPECTROGRAM_PROTOTYPE/TODO.md)
подключает Cache/Scheduler к первому прибору на синтетическом I/Q.

[TODO_018 — Full Span](todos/TODO_018_FULL_SPAN_PROTOTYPE/TODO.md)
добавляет обзорный спектр и временное переключение вкладками с общим I/Q.

[TODO_019 — I/Q Waveform](todos/TODO_019_IQ_WAVEFORM_PROTOTYPE/TODO.md)
добавляет третью вкладку с I/Q осциллограммой и своим временным видом.

[Базовый замер Waveform на 192 кГц](docs/history/WAVEFORM_RESPONSE_BASELINE.md)
фиксирует отклик зума и сдвига для восстановленной версии `47e1970`.
Измеритель запускается отдельно от приложения.

[TODO_020 — общий кэш и планировщик Waveform](todos/TODO_020_WAVEFORM_SHARED_CACHE/TODO.md)
реализован на `dev_fix_rendering`. У GCC и Clang по 190 успешных тестов.
Quick CI завершился на имеющихся диагностических сообщениях Cppcheck.
[Сравнение GUI response timing](docs/history/WAVEFORM_SHARED_CACHE.md).

[TODO_021 — отзывчивая навигация Viewer](todos/TODO_021_VIEWER_RESPONSIVE_VIEWPORT/TODO.md)
принят и закрыт 2026-12-21 на `fce2b0a`. Зафиксированы результаты
холодного зума, прогретого возврата и сдвига, включая замедление по метрике
максимальной межкадровой паузы. Time–Freq остаётся основным видом Viewer.
Classic Waterfall перенесён к этапу живого обзора во вторую очередь.

[TODO_023 — живой Viewer](todos/TODO_023_VIEWER_LIVE_SOURCE/TODO.md)
подключает потоковый повтор из записи и синтезатора. Работа из
`dev-viewer-live-source` интегрирована в локальную `dev` fast-forward до
`6085028`. Обычное открытие и повтор той же GQRX-записи при
15 Мвыб/с проверены offscreen и на рабочем столе X11.
[Результаты smoke](todos/TODO_023_VIEWER_LIVE_SOURCE/TODO.md#paired-viewer-smoke).

[TODO_022 — импорт записей](todos/TODO_022_VIEWER_IQ_IMPORT/TODO.md)
подключает Anritsu MS2830A DGZ/XML к общему диапазонному источнику в `dev`.
Реальная запись Anritsu и открытие GQRX проверены
[offscreen](todos/TODO_022_VIEWER_IQ_IMPORT/TODO.md#anritsu-offscreen).

[TODO_024 — готовый растр при прокрутке Spectrogram](todos/TODO_024_SPECTROGRAM_RASTER_PREFETCH/TODO.md)
реализован. Готовые растры из коридора переиспользуются при прокрутке.
[Замер на записи GQRX и синтезаторе](todos/TODO_024_SPECTROGRAM_RASTER_PREFETCH/TODO.md#offscreen).
I/Q Waveform и Time Overview используют общий кадр со шкалой времени.
[Прогретая прокрутка проверена offscreen на записи GQRX](todos/TODO_024_SPECTROGRAM_RASTER_PREFETCH/TODO.md#waveform-offscreen).

[TODO_025 — обновление статического анализа CI](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md)
содержит закреплённый образ `iqscope-ci:analysis` с Clang 23.1.8
и результаты разбора диагностик. Release из нового образа прошёл 199 тестов.
На принимающем хосте повторено расхождение LOD в генерации x87-кода
Clang 18. Проверки Clang 23.1.8 прошли в Debug (199/199) и TSan (159/159).
[Результаты и среда](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#проверка-на-принимающем-хосте).
Минимальный пробник воспроизводит дефект также на LLVM 19.1.7.
Исправление есть в исходниках LLVM 20.1.0 и подтверждено прогоном
с backend 20.1.8. [Матрица LLVM 18–23](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#минимальный-ir-и-граница-исправления-llvm).
Штатный workflow переключён на `iqscope-ci:3`. [Сборка образа](docs/GDI_CI.md).
[Штатный полный CI на :3](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#штатный-ci-на-iqscope-ci3)
прошёл с кодом 0, включая отдельную задачу TSan.

## Next Action

Для адаптации clang-tidy и Cppcheck выбран `iqscope-ci:toolchain-test`
с GCC 14.2.0 и Clang 23.1.8. Образ прошёл отдельные Debug, ASan/UBSan
и TSan-проверки. Открытые диагностики и версии инструментов указаны
[в результатах проверки](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#проверка-кандидата).
[Полный профиль на кандидате](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#полный-профиль-на-кандидате)
остановился на двух замечаниях clang-tidy. Остальные этапы
выполнены отдельно. ASan/UBSan и TSan прошли по 159 тестов.
[Повтор только clang-tidy](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#повтор-clang-tidy-после-исправлений)
на кандидате прошёл с кодом 0.
[Повтор Cppcheck](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#повтор-cppcheck-после-разбора-блокирующих-диагностик)
сократил число диагностик с 65 до 57.
[Точечные подавления на кандидате](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#точечные-подавления-cppcheck-на-кандидате)
дали код 0. Новая диагностика того же правила дала код 1 в контрольном прогоне.
[Полный CI с точечными подавлениями](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md#полный-ci-с-точечными-подавлениями)
на образе-кандидате прошёл с кодом 0, включая отдельную задачу TSan.

Компоновка и связи приборов остаются в [TODO_007](todos/TODO_007_VIEWER_WORKSPACE/TODO.md).
Независимая приёмка P7 остаётся открытой. Операции GDI приостановлены.
Локальный CI выполняется через [Docker и act](docs/BUILD.md#ci).

[Предыдущие проверки, SHA, результаты и ограничения](docs/history/PROGRESS.md).

## Текущее состояние (2026-12-12)

[Открыть раздел](docs/history/PROGRESS.md#текущее-состояние-2026-12-12)

### Базовая реализация ResourceBudget

[Открыть раздел](docs/history/PROGRESS.md#базовая-реализация-resourcebudget)

### Предыдущее завершение архитектурного согласования

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-завершение-архитектурного-согласования)

### Предыдущее согласование shutdown и диагностики 1–5

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-согласование-shutdown-и-диагностики-15)

### Предыдущее согласование ROI-1–4

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-согласование-roi-14)

### Предыдущее согласование вопросов 6–9 и ROI-workflow

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-согласование-вопросов-69-и-roi-workflow)

### Предыдущее согласование вопросов 1–5 (2026-12-12)

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-согласование-вопросов-15-2026-12-12)

### Предыдущие результаты (2026-12-11)

[Открыть раздел](docs/history/PROGRESS.md#предыдущие-результаты-2026-12-11)

## История проектирования

[Открыть раздел](docs/history/PROGRESS.md#история-проектирования)
