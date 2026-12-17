# ResourceBudget и ProcessMemoryStats

## L2 resource-budget

- Design: Accepted
- Implementation: Partial
- Verification: Partial
- Scope: Резервы управляемой памяти и диагностическое чтение статистики процесса Linux.

### Purpose and capabilities

Ограничение учтённых резервов и отдельное наблюдение за фактической памятью процесса.

### Owner and boundaries

ResourceBudget владеет допуском и учётом. Наблюдаемые счётчики ProcessMemoryStats не управляют admission.

### Interfaces

ResourceBudget, MemoryReservation и ProcessMemoryStats в публичных заголовках.

### Reuse / extension points

Подключать будущие кэш, FFT pool и scheduler к существующему учёту и lifetime резервов.

### Implementation scope

Базовые резервы и наблюдение реализованы. Интеграция с кэшем, пулом FFT, scheduler и GPU остаётся вне принятого инкремента.

### Сохранённое описание и навигация

Qt-free core управляет допуском и временем жизни учтённых резервов.
ProcessMemoryStats отдельно считывает наблюдаемую память Linux. Системные
наблюдения относятся к диагностике. Admission использует учтённые резервы.
За типами и фактическим поведением обращаться к
[публичным заголовкам](../../../include/iqscope/resources) и
[реализации](../../../src/core/resources). При подключении кэша, FFT pool или
scheduler сначала проверить существующий MemoryReservation и единый бюджет.

- [Тесты ресурса и памяти](../../../tests/unit/resources).
- [Контракт бюджета](../contracts/CACHE_SCHEDULER.md#4-общий-бюджет-управляемой-памяти-вариант-c), [LRU и pinning](../contracts/CACHE_SCHEDULER.md#5-lru-pinning-и-lifetime-вариант-c).
- [Критерии приёмки и профилирования](../contracts/ROI_WORKFLOW.md).
- [История базового инкремента и неполных проверок](../../history/PROGRESS.md#базовая-реализация-resourcebudget).
- Принятый кандидат TODO_001: enum с базой `std::uint8_t`, `Invalid` —
  недопустимое значение accuracy; именованные borrowed procfs inputs.
  Поведение бюджета и наблюдаемой памяти прежнее. Локальный smoke и полный
  Standard CI пройдены, TODO_001 закрыт 2026-12-16.
- [Разбор CI FAIL](../../../todos/TODO_001_RESOURCE_BUDGET_CI/TODO.md) и
  [финальная приёмка](../../../todos/TODO_001_RESOURCE_BUDGET_CI/evidence/ACCEPTANCE.md).
  Implementation/Verification остаются Partial для всей подсистемы:
  интеграция в кэш, FFT pool, scheduler и GPU ещё предстоит.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Бюджет управляемой памяти](../contracts/CACHE_SCHEDULER.md#4-общий-бюджет-управляемой-памяти-вариант-c) |
| Source | [ResourceBudget.cpp](../../../src/core/resources/ResourceBudget.cpp) |
| Tests | [ResourceBudgetTest.cpp](../../../tests/unit/resources/ResourceBudgetTest.cpp) |
| Evidence | [Приёмка TODO_001](../../../todos/TODO_001_RESOURCE_BUDGET_CI/evidence/ACCEPTANCE.md) |
| ADR | [Управляемые ресурсы приложения](../../adr/ADR-005-ownership-shutdown.md) |
