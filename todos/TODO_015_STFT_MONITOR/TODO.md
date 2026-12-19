# Диагностика STFT в Performance Monitor

## Metadata

```json
{
  "id": "TODO_015",
  "title": "Диагностика STFT в Performance Monitor",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "performance-monitor", "action": "EXTEND"},
      {"id": "self-benchmark", "action": "EXTEND"},
      {"id": "stft-prefetch-lod", "action": "EXTEND"},
      {"id": "typed-cache", "action": "EXTEND"},
      {"id": "task-scheduler", "action": "REUSE"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подключить Scheduler и Prefetch / LOD к Performance Monitor на задачах Quick Benchmark.

## Scope

Показ диагностических снимков, полученных при работе Quick Benchmark.
Показ данных Viewer и его жизненный цикл входят в следующие инкременты.

## Acceptance Criteria

- AC-01: Scheduler отображает очередь по приоритетам, занятость
  воркеров, причины ожидания и исходы задач.
- AC-02: Prefetch / LOD отображает использование, наблюдаемые вытеснения,
  покрытие Sparse Preview и задержки готовности тайлов.
- AC-03: Панель явно указывает источник и состояние выборки. Обновление
  использует существующий таймер видимой панели и не ставит очередь снимков.

## Progress

Вкладки подключены к живым снимкам Quick Benchmark. Добавлена регрессия
для отличия вытеснения от инвалидации. Тесты, бенчмарки и CI не запускались.

## Architecture Coverage

Расширены [Performance Monitor](../../docs/architecture/systems/PERFORMANCE_MONITOR.md),
[Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark),
[STFT prefetch и LOD](../../docs/architecture/systems/STFT_PREFETCH_LOD.md),
[TypedCache](../../docs/architecture/systems/PLANNED.md#l2-typed-cache).
Переиспользован [TaskScheduler](../../docs/architecture/systems/PLANNED.md#l2-task-scheduler).
L4: [панель](../../src/app/PerformanceMonitorDock.cpp),
[снимки Quick](../../src/app/BenchmarkCore.cpp),
[регрессия кэша](../../tests/unit/cache/TypedCacheTest.cpp).
