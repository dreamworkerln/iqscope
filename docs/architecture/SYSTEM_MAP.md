# Карта механизмов IQScope

Контракты и реализация имеют независимые статусы. Этапы и итоговые gates
доступны в [ROADMAP](../../ROADMAP.md).

## Mechanisms

| ID | Mechanism / aliases | Owner / boundary | Implementation | L2 |
| --- | --- | --- | --- | --- |
| resource-budget | ResourceBudget, MemoryReservation, ProcessMemoryStats, admission | Qt-free core / учёт и наблюдение ресурсов | Partial | [Обзор](systems/RESOURCE_BUDGET.md#l2-resource-budget) |
| spectral | FFT, STFT, Window, Spectrum, SelectionFft | Qt-free core / синхронные спектральные вычисления | Partial | [Обзор](systems/SPECTRAL.md#l2-spectral) |
| coordinates | SampleCoordinates, TimeCoordinates, FrequencyCoordinates, PhysicalRoi | Qt-free core / координаты сигнала | Implemented | [Обзор](systems/COORDINATES.md#l2-coordinates) |
| iq-io | RawIqFile, SampleBlock, GQRX, SyntheticIqSource | Qt-free IO / диапазонное чтение | Implemented | [Обзор](systems/IQ_IO.md#l2-iq-io) |
| iq-synthesizer | IqSynthesizer, synthetic I/Q, tone, linear chirp | Qt-free core / программный источник отсчётов | Implemented | [Обзор](systems/IQ_SYNTHESIZER.md#l2-iq-synthesizer) |
| sidecar | SidecarRecording, SidecarCodec, SidecarFile, RecordingMetadataStore | Qt-free модель и Qt application / метаданные записи | Implemented | [Обзор](systems/SIDECAR.md#l2-sidecar) |
| logging | Logger, LogQueue, QtLogBridge, LoggingSettings | Qt-free core и Qt application / логирование | Implemented | [Обзор](systems/LOGGING.md#l2-logging) |
| build-info | Version, BuildInfo, build provenance | Qt-free core / версия сборки | Implemented | [Обзор](systems/BUILD_INFO.md#l2-build-info) |
| performance-monitor | Performance Monitor, View → Performance Monitor | Qt application / показ текущих метрик | Partial | [Обзор](systems/PERFORMANCE_MONITOR.md#l2-performance-monitor) |
| system-info | SystemInfo, runtime environment | Qt application / сведения о среде | Partial | [Обзор](systems/PLANNED.md#l2-system-info) |
| self-benchmark | BenchmarkDialog, suites, report | Qt application / оркестрация измерений | Partial | [Обзор](systems/PLANNED.md#l2-self-benchmark) |
| typed-cache | Typed Cache, LRU, CacheLease, STFT keys | Qt-free core / хранение и выдача записей | Partial | [Обзор](systems/PLANNED.md#l2-typed-cache) |
| task-scheduler | TaskScheduler, queues, cancellation, prefetch | Qt application / планирование | Partial | [Обзор](systems/PLANNED.md#l2-task-scheduler) |
| inflight-registry | InFlightRegistry, StftRequestHandle, deduplication | Qt application / подписки и готовность STFT | Partial | [Обзор](systems/PLANNED.md#l2-inflight-registry) |
| stft-prefetch-lod | StftPrefetch, StftLodEngine, Exact Aggregate, Sparse Preview | Qt application / интерес viewport, Qt-free core / агрегация | Partial | [Обзор](systems/STFT_PREFETCH_LOD.md#l2-stft-prefetch-lod) |
| fft-context-pool | FftContextPool, workspace | Qt-free FFT / контексты | Implemented | [Обзор](systems/PLANNED.md#l2-fft-context-pool) |
| application-shutdown | shutdown, drain, main window close | Qt application / завершение фоновой работы | Partial | [Обзор](systems/APPLICATION_SHUTDOWN.md#l2-application-shutdown) |
| viewer-presentation | Viewer, Full Span, Spectrogram, 3D Spectrogram, I/Q Waveform, AnritsuMetadata, viewport, measurements | Qt Viewer / открытие источников, представление и общие ресурсы прототипов | Partial | [Обзор](systems/PLANNED.md#l2-viewer-presentation) |
| roi-workflow | ROI collection, IqSourceView, time crop, DSP export | ROI-1–4 / границы коллекций, views и материализации | Planned | [Обзор](systems/PLANNED.md#l2-roi-workflow) |
| sdr-live | PacedIqSource, Replay, live source, SDR backends, air history | Публикация доступного I/Q, далее аппаратный приём и история | Partial | [Обзор](systems/PLANNED.md#l2-sdr-live) |
| recording | Recording, raw formats, recovery | Прикладная запись / recovery | Planned | [Обзор](systems/PLANNED.md#l2-recording) |
| post-mvp-analysis | Phase, channel waveform, selection spectrum | Инструменты после MVP / интерфейсы отдельных приборов уточняются | Planned | [Обзор](systems/PLANNED.md#l2-post-mvp-analysis) |

## Механизмы с реализацией

Пояснения прежнего пилота к действующему реестру выше.

| Механизм и поисковые названия | Владелец и маршрут | Реализация и проверка |
| --- | --- | --- |
| Managed memory, admission, ResourceBudget, MemoryReservation, ProcessMemoryStats | Qt-free core, [ресурсы и интеграция](systems/RESOURCE_BUDGET.md) | Базовый бюджет и наблюдение за памятью реализованы. TODO_001 закрыт, Standard CI PASS; Viewer использует общий бюджет с Cache/Scheduler |
| FFT, STFT, Window, Spectrum, selection FFT | Qt-free core, [спектральные механизмы](systems/SPECTRAL.md) | Расчёт и сетки реализованы частично относительно Viewer. Тайлы используются Spectrogram; измерения Viewer остаются отдельным этапом |
| SampleCoordinates, TimeCoordinates, FrequencyCoordinates, PhysicalRoi | Qt-free core, [карточка](systems/COORDINATES.md), [ADR-040](../adr/ADR-040-coordinates.md), [API](../../include/iqscope/coordinates), [тесты](../../tests/unit/coordinates) | Базовые типы и физические ROI реализованы. Экранные преобразования и полный ROI workflow имеют отдельные контракты |
| RawIqFile, SampleBlock, GQRX, SyntheticIqSource | Qt-free core, [карточка](systems/IQ_IO.md), [контракт чтения](../IO.md), [API](../../include/iqscope/io), [тесты](../../tests/unit/io) | Диапазонное чтение и тестовый источник. Контракт live — отдельный |
| Sidecar, codec, preflight, store | Qt-free IO и application, [карточка](systems/SIDECAR.md), [формат и границы владения](../SIDECAR.md), [application](../../src/app), [тесты](../../tests/unit/app) | Базовые codec, read-only preflight и store; recording/recovery — отдельный scope |
| Logging, LogQueue, QtLogBridge | Qt-free core и application, [карточка](systems/LOGGING.md), [спецификация](../LOGGING.md), [core](../../src/core/logging), [тесты](../../tests/unit/logging) | Реализован базовый инкремент, границы и проверки в спецификации |

## Согласованное развитие

| Механизм | Маршрут |
| --- | --- |
| BuildInfo, SystemInfo, Help → Benchmark, provenance | [Порядок 11.28](contracts/SELF_BENCHMARK.md), [требования](../REQUIREMENTS.md) и [история](../history/PROGRESS.md). Есть базовый Version, см. [API](../../include/iqscope/Version.hpp), [реализация](../../src/core/Version.cpp) и [smoke test](../../tests/unit/BuildSmokeTest.cpp) |
| Typed Cache, LRU, CacheLease, STFT keys, FftContextPool, TaskScheduler | [Cache/Scheduler Q1–9](contracts/CACHE_SCHEDULER.md), в том числе [общий бюджет Q4](contracts/CACHE_SCHEDULER.md#4-общий-бюджет-управляемой-памяти-вариант-c) и [LRU, pinning, lifetime Q5](contracts/CACHE_SCHEDULER.md#5-lru-pinning-и-lifetime-вариант-c). [Валидация Q11](contracts/ROI_WORKFLOW.md#вопрос-11-тестирование-профилирование-и-приёмка-c) и [порядок 11.26](contracts/ROI_WORKFLOW.md#1126-утверждённый-порядок-реализации). Для reuse открыть карточки [ResourceBudget](systems/RESOURCE_BUDGET.md) и [FFT](systems/SPECTRAL.md) |
| Spectrogram, waveform/LOD, координаты viewport, measurements | [ADR](../adr/README.md), включая 009–023 и 040–042; модули уточняются по [ROADMAP](../../ROADMAP.md) |
| ROI collection, IqSourceView, time crop, DSP export | [ROI-1–4](contracts/ROI_CONTRACTS.md), [workflow и приёмка](contracts/ROI_WORKFLOW.md) |
| SDR, live, recording, recovery | [ADR-028–037](../adr/README.md), [требования](../REQUIREMENTS.md) |
| Phase, channel waveform, selection spectrum | [ADR-051–053](../adr/README.md), совместимость MVP — ADR-050 |

[Карточки](systems/README.md) · [Спецификации](specifications/README.md) ·
[Сквозные контракты](contracts/README.md) · [Архитектура](../ARCHITECTURE.md).
Перед новым механизмом также проверить исходники и тесты по имени и синонимам.
