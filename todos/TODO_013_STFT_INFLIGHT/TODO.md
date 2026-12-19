# InFlightRegistry и подписки STFT

## Metadata

```json
{
  "id": "TODO_013",
  "title": "InFlightRegistry и подписки STFT",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "inflight-registry", "action": "NEW"},
      {"id": "task-scheduler", "action": "EXTEND"},
      {"id": "typed-cache", "action": "REUSE"},
      {"id": "self-benchmark", "action": "EXTEND"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Объединить одинаковые расчёты STFT и поддержать независимую отмену, ревизии и поколения потребителей.

## Scope

Выполнить базовый STFT-путь вопроса 8 в
[Cache/Scheduler](../../docs/architecture/contracts/CACHE_SCHEDULER.md).
Общий расчёт определяется физическим ключом тайла и покрытием, а
подписка — потребителем, его текущим поколением и индивидуальным ID.

## Acceptance Criteria

- AC-01: Одновременные запросы на тот же результат присоединяются к
  одной задаче. Отмена одной подписки сохраняет оставшийся интерес.
- AC-02: Последняя отписка запрашивает отмену задачи. Если новый спрос
  приходит после stop, ограниченный преемник ждёт завершения предыдущей.
- AC-03: Новая ревизия источника отменяет устаревшие задачи. Готовность
  не переносит payload в уведомление, а чтение через RequestHandle
  проверяет поколение и берёт текущий CacheLease.
- AC-04: Quick содержит измерение для 1, 8 и 32 потребителей. Отчёт
  показывает физические задачи и присоединения.

## Progress

Реализованы подписки, проверка поколения, смена приоритета ожидающей
задачи и bounded successor. Для получения результата клиент ждёт
завершение и вызывает acquire у RequestHandle. Будущая доставка
событий приборов Viewer сможет делать тот же вызов после перехода
в GUI-поток. Приложение, бенчмарки, тесты и CI не запускались.

## Architecture Coverage

Инкремент вводит [InFlightRegistry](../../docs/architecture/systems/PLANNED.md#l2-inflight-registry) и дополняет [TaskScheduler](../../docs/architecture/systems/PLANNED.md#l2-task-scheduler)
с переиспользованием [TypedCache](../../docs/architecture/systems/PLANNED.md#l2-typed-cache)
и расширением [Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark).
L4: [реестр и подписки](../../src/app/StftTilePipeline.cpp),
[обработка завершения](../../src/app/TaskScheduler.cpp),
[проверка отмены](../../tests/unit/app/StftInFlightTest.cpp).
