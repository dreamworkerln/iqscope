# Карта механизмов IQScope

Контракты и реализация имеют независимые статусы. Этапы и итоговые gates
доступны в [ROADMAP](../../ROADMAP.md).

## Механизмы с реализацией

| Механизм и поисковые названия | Владелец и маршрут | Реализация и проверка |
| --- | --- | --- |
| Managed memory, admission, ResourceBudget, MemoryReservation, ProcessMemoryStats | Qt-free core, [ресурсы и интеграция](systems/RESOURCE_BUDGET.md) | Базовый бюджет и наблюдение за памятью реализованы. TODO_001 закрыт, Standard CI PASS; интеграция в Cache/Scheduler предстоит |
| FFT, STFT, Window, Spectrum, selection FFT | Qt-free core, [спектральные механизмы](systems/SPECTRAL.md) | Расчёт и сетки реализованы частично относительно Viewer. Тайлы и GUI — следующие этапы |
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
