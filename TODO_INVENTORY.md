# TODO Inventory

Canonical tasks are stored in todos/TODO_NNN_NAME/TODO.md, including
terminal records in todos/archive/. See [TODO policy](docs/development/TODO_MANAGEMENT_POLICY.md).
Do not edit generated rows or infer permission from READY.

## Agreed Next-Action Order

[TODO_003 — базовый GUI](todos/TODO_003_BASE_GUI/TODO.md) содержит реализованный первый инкремент Performance Monitor.
[SystemInfo](todos/TODO_004_SYSTEM_INFO/TODO.md) реализован в первом объёме.
[Диалог Benchmark](todos/TODO_005_BENCHMARK_DIALOG/TODO.md) реализован.
[Первый BenchmarkRunner](todos/TODO_006_BENCHMARK_RUNNER/TODO.md) реализован.
[Прототип I/Q-синтезатора](todos/TODO_009_IQ_SYNTHESIZER_PROTOTYPE/TODO.md) реализован.
[FFT/STFT Benchmark](todos/TODO_008_BENCHMARK_FFT_STFT/TODO.md) подключён в Quick.
[ResourceBudget Contention](todos/TODO_010_BENCHMARK_RESOURCE_CONTENTION/TODO.md) реализован.
[Typed Cache / LRU / CacheLease](todos/TODO_011_TYPED_CACHE/TODO.md) реализован.
[STFT-тайлы, пул FFT и TaskScheduler](todos/TODO_012_STFT_TILE_SCHEDULING/TODO.md) реализованы.
[InFlightRegistry и подписки STFT](todos/TODO_013_STFT_INFLIGHT/TODO.md) реализованы.
[STFT prefetch и LOD](todos/TODO_014_STFT_PREFETCH_LOD/TODO.md) доступны в pipeline и Quick.
[Диагностика STFT](todos/TODO_015_STFT_MONITOR/TODO.md) доступна в Performance Monitor.
[Штатное завершение текущих фоновых задач](todos/TODO_016_BACKGROUND_SHUTDOWN/TODO.md) подключено к закрытию окна.
[Прототип спектрограммы](todos/TODO_017_SPECTROGRAM_PROTOTYPE/TODO.md) подключён к Viewer.
[Full Span](todos/TODO_018_FULL_SPAN_PROTOTYPE/TODO.md) доступен на соседней вкладке.
[I/Q Waveform](todos/TODO_019_IQ_WAVEFORM_PROTOTYPE/TODO.md) доступен на третьей вкладке.

Черновик [перевода Waveform на общие ресурсы Viewer](todos/TODO_020_WAVEFORM_SHARED_CACHE/TODO.md) ожидает обсуждения.

## Generated Task Inventory

<!-- BEGIN GENERATED TODO INVENTORY -->
| ID | Title | Design | Execution | Verification | Scheduling |
| --- | --- | --- | --- | --- | --- |
| [TODO_001](todos/TODO_001_RESOURCE_BUDGET_CI/TODO.md) | Разбор CI FAIL ResourceBudget | ACCEPTED | CLOSED | PASS | — |
| [TODO_002](todos/TODO_002_BUILD_INFO/TODO.md) | BuildInfo: происхождение сборки | ACCEPTED | CLOSED | PASS | — |
| [TODO_003](todos/TODO_003_BASE_GUI/TODO.md) | Базовый GUI IQScope | ACCEPTED | IMPLEMENTED | PASS | READY |
| [TODO_004](todos/TODO_004_SYSTEM_INFO/TODO.md) | SystemInfo: окружение запуска IQScope | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_005](todos/TODO_005_BENCHMARK_DIALOG/TODO.md) | Self Benchmark: диалог запуска | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_006](todos/TODO_006_BENCHMARK_RUNNER/TODO.md) | Self Benchmark: первый запуск и отчёт | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_007](todos/TODO_007_VIEWER_WORKSPACE/TODO.md) | Viewer: компоновка и связь приборов | DRAFT | OPEN | NOT_RUN | DEFERRED |
| [TODO_008](todos/TODO_008_BENCHMARK_FFT_STFT/TODO.md) | Self Benchmark: измерения FFT и STFT | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_009](todos/TODO_009_IQ_SYNTHESIZER_PROTOTYPE/TODO.md) | Прототип I/Q-синтезатора | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_010](todos/TODO_010_BENCHMARK_RESOURCE_CONTENTION/TODO.md) | Self Benchmark: конкуренция ResourceBudget | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_011](todos/TODO_011_TYPED_CACHE/TODO.md) | Typed Cache, LRU и CacheLease | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_012](todos/TODO_012_STFT_TILE_SCHEDULING/TODO.md) | STFT-тайлы, пул FFT и TaskScheduler | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_013](todos/TODO_013_STFT_INFLIGHT/TODO.md) | InFlightRegistry и подписки STFT | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_014](todos/TODO_014_STFT_PREFETCH_LOD/TODO.md) | STFT prefetch и прогрессивный LOD | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_015](todos/TODO_015_STFT_MONITOR/TODO.md) | Диагностика STFT в Performance Monitor | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_016](todos/TODO_016_BACKGROUND_SHUTDOWN/TODO.md) | Штатное завершение фоновых задач IQScope | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_017](todos/TODO_017_SPECTROGRAM_PROTOTYPE/TODO.md) | Прототип спектрограммы Viewer | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_018](todos/TODO_018_FULL_SPAN_PROTOTYPE/TODO.md) | Прототип Full Span Viewer | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_019](todos/TODO_019_IQ_WAVEFORM_PROTOTYPE/TODO.md) | Прототип I/Q Waveform Viewer | ACCEPTED | IMPLEMENTED | NOT_RUN | READY |
| [TODO_020](todos/TODO_020_WAVEFORM_SHARED_CACHE/TODO.md) | I/Q Waveform: TypedCache и общие ресурсы Viewer | ACCEPTED | IMPLEMENTED | FAIL | READY |
| [TODO_021](todos/TODO_021_VIEWER_RESPONSIVE_VIEWPORT/TODO.md) | Viewer: предвыборка, готовый вид и отрисовка линий | ACCEPTED | CLOSED | PASS | — |
| [TODO_022](todos/TODO_022_VIEWER_IQ_IMPORT/TODO.md) | Viewer: импорт записей GQRX и Anritsu | ACCEPTED | IMPLEMENTED | PASS | READY |
| [TODO_023](todos/TODO_023_VIEWER_LIVE_SOURCE/TODO.md) | Viewer: один диапазонный источник для файла и живого потока | ACCEPTED | PARTIAL | PARTIAL | READY |
| [TODO_024](todos/TODO_024_SPECTROGRAM_RASTER_PREFETCH/TODO.md) | Spectrogram: готовые растровые тайлы для плавной прокрутки | ACCEPTED | IMPLEMENTED | PARTIAL | READY |
| [TODO_025](todos/TODO_025_CI_STATIC_ANALYZERS/TODO.md) | Обновление статического анализа CI и адаптация к Cppcheck 2.23.0 | DRAFT | OPEN | NOT_RUN | READY |
<!-- END GENERATED TODO INVENTORY -->
