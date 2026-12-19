# STFT prefetch и прогрессивный LOD

## Metadata

```json
{
  "id": "TODO_014",
  "title": "STFT prefetch и прогрессивный LOD",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "stft-prefetch-lod", "action": "NEW"},
      {"id": "spectral", "action": "EXTEND"},
      {"id": "task-scheduler", "action": "EXTEND"},
      {"id": "inflight-registry", "action": "REUSE"},
      {"id": "typed-cache", "action": "EXTEND"},
      {"id": "self-benchmark", "action": "EXTEND"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подключить соседние P2-тайлы, точные временные агрегаты и явно обозначенный Sparse Preview.

## Scope

Базовые механизмы прикладной предвыборки и временной редукции по
[вопросу 9](../../docs/architecture/contracts/CACHE_SCHEDULER.md#9-prefetch-и-прогрессивный-lod-вариант-c).
Интеграция с отображением Viewer и полная статистика переходов
остаются частью последующих инкрементов.

## Acceptance Criteria

- AC-01: Предвыборка учитывает границы доступных тайлов и направление
  при фиксированной суммарной глубине. Отмена затрагивает собственные
  подписки. P2 использует общий Scheduler и не вытесняет записи.
- AC-02: Exact Max/Mean обрабатывает все доступные кадры строки.
  Sparse обрабатывает детерминированную выборку. Ключ и покрытие
  отражают режим и схему. Совместимый Exact имеет приоритет при чтении.
- AC-03: Quick подключает измерение предвыборки и обеих стратегий LOD
  на воспроизводимом синтетическом сигнале.

## Progress

Реализованы координатор, редукция и сценарии Quick. Добавлены
регрессии для предвыборки, покрытия и выбора уровня. Бенчмарки,
тесты и CI не запускались.

## Architecture Coverage

Новый механизм [STFT prefetch и LOD](../../docs/architecture/systems/STFT_PREFETCH_LOD.md#l2-stft-prefetch-lod)
расширяет [спектральный слой](../../docs/architecture/systems/SPECTRAL.md#l2-spectral),
[TypedCache](../../docs/architecture/systems/PLANNED.md#l2-typed-cache),
[TaskScheduler](../../docs/architecture/systems/PLANNED.md#l2-task-scheduler)
и [Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark).
Переиспользует [InFlightRegistry](../../docs/architecture/systems/PLANNED.md#l2-inflight-registry).
L4: [предвыборка](../../src/app/StftPrefetch.cpp),
[редукция](../../src/core/fft/StftLod.cpp),
[бенчмарки](../../src/app/BenchmarkCore.cpp).
