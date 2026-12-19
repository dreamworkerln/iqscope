# Typed Cache, LRU и CacheLease

## Metadata

```json
{
  "id": "TODO_011",
  "title": "Typed Cache, LRU и CacheLease",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "typed-cache", "action": "EXTEND"},
      {"id": "resource-budget", "action": "EXTEND"},
      {"id": "self-benchmark", "action": "EXTEND"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Реализовать Qt-free кэш с типизированным ключом, immutable lease и переиспользованием общего ResourceBudget по 11.26.2.

## Scope

Создать Qt-free TypedCache с общим ResourceBudget, локальным лимитом
по байтам, вытеснением LRU и CacheLease по
[контракту Cache/Scheduler](../../docs/architecture/contracts/CACHE_SCHEDULER.md).
Ключи STFT и геометрия тайлов относятся к следующему инкременту.

Владелец также поручил подключить доступные сейчас сценарии
[Self Benchmark](../../docs/architecture/contracts/SELF_BENCHMARK.md):
Cache/LRU, чтение IQ-файлов и задержку Qt event loop. Результаты
ограничены соответствующими путями ядра и приложения.

## Acceptance Criteria

- AC-01: Публикация передаёт существующий резерв и неизменяемые данные
  без копии и повторного списания. CacheLease удерживает результат
  независимо от времени жизни кэша.
- AC-02: LRU пропускает закреплённые записи. Инвалидация исключает
  запись из поиска и сохраняет старые lease. Retired остаётся
  учтённым до освобождения payload.
- AC-03: Изменение лимита освобождает доступные LRU. При закреплённых
  данных кэш сообщает об отсрочке. Снимок разделяет активные,
  закреплённые, вытесняемые и retired данные.
- AC-04: Для доступных путей Quick выдаёт реальные измерения кэша,
  IQ-файла и Qt event loop с отдельно обозначенными единицами и
  ограничениями. Массовый выбор сценариев доступен, изначально
  ни один сценарий не выбран.

## Progress

Реализованы TypedCache, LRU и CacheLease. В Quick подключены Cache/LRU,
IQ File I/O и Qt Event Loop. Чтение измеряется на временном CF32_LE
с прогретым страничным кэшем ОС. Qt измеряет обмен между рабочим потоком
и обработчиком события. Добавлены проверки инвариантов кэша. Тесты,
приложение и CI не запускались.

## Architecture Coverage

Инкремент дополняет [Typed Cache](../../docs/architecture/systems/PLANNED.md#l2-typed-cache),
[ResourceBudget](../../docs/architecture/systems/RESOURCE_BUDGET.md) и
[Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark)
из [карты механизмов](../../docs/architecture/SYSTEM_MAP.md#mechanisms).

L4: [TypedCache](../../include/iqscope/cache/TypedCache.hpp),
[CacheLease](../../include/iqscope/cache/CacheLease.hpp),
[проверки](../../tests/unit/cache/TypedCacheTest.cpp),
[сценарии Quick](../../src/app/BenchmarkCore.cpp).
