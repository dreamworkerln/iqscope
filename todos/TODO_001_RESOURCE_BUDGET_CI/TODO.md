# Разбор CI FAIL ResourceBudget

## Metadata

```json
{
  "id": "TODO_001",
  "title": "Разбор CI FAIL ResourceBudget",
  "design": "ACCEPTED",
  "execution": "CLOSED",
  "verification": "PASS",
  "created": "2026-12-15",
  "updated": "2026-12-16",
  "validation_gates": [
    {
      "id": "LOCAL_SOURCE_SANITY",
      "required": true,
      "result": "PASS",
      "evidence": "evidence/ACCEPTANCE.md"
    },
    {
      "id": "STANDARD_CI",
      "required": true,
      "result": "PASS",
      "evidence": "evidence/ACCEPTANCE.md"
    },
    {
      "id": "FORMAT_CLEAN",
      "required": true,
      "result": "PASS",
      "evidence": "evidence/ACCEPTANCE.md"
    }
  ],
  "architecture_coverage": {
    "impact": "UNASSESSED",
    "mechanisms": [],
    "result": "NOT_RUN",
    "legacy": {
      "baseline_commit": "c179909de9d44a0a9c343f08fc83c7d9c498594e",
      "reason": "Исторически закрытая задача до внедрения P7/1. Новый архитектурный gate при переносе не выполнялся."
    }
  }
}
```

## Description

Первый продуктовый пункт после миграции по
[согласованному порядку работ](../../docs/history/CONTINUE.md).
Владелец сообщил FAIL Standard CI job `d80a4f3d39a74306acfa966af2caad81`
для `76092b740de5c8d90aa0e85172963e4b99bbeb95`. Причина: блокирующий
clang-tidy (15 уникальных замечаний) и одно неблокирующее замечание format.
[Импортированный результат](evidence/ORIGINAL_CI.md). Связь с работами
11.28 и 11.26.2 — [дорожная карта](../../ROADMAP.md).

## Scope

2026-12-15: владелец поручил перейти к TODO_001 после ремонта документации;
после предъявления диагноза и предлагаемого scope и подтверждения публикации
ответил «продолжай». Это принято как разрешение на представленные исправления,
не на отдельный запуск GDI CI или закрытие задачи. Исходный DRAFT сохранён
в Git-истории (base `84eaec93988237ab6f31cd7b5b6be53f3fc35dec`).

- Вычислять константы в `std::size_t`, исправить форматирование.
- Явные базовые типы трёх enum (`std::uint8_t`); допустимые значения без
  изменений. `MemoryAccuracy::Invalid` — именованный недопустимый sentinel
  для проверки отказа без намеренного out-of-range cast. Не вводить новые
  допустимые режимы или сериализацию; полная пересборка обязательна из-за ABI.
- `LinuxProcessMemoryInputs` — именованные заимствованные потоки status и
  rollup; обновить все вызовы парсера, включая три существующих теста.
- Явно проверить оба уровня optional в тесте профилирования до доступа.
- 2026-12-15: владелец согласовал замену ручного суммирования в тесте
  `ConcurrentResizeAndReleaseMaintainAccounting` на `std::accumulate` с
  `std::size_t{0}` и повторный GDI CI `full` после receipt.
- Не менять бюджет, алгоритмы, владельцев, требования, настройки CI,
  suppressions, пороги или покрытие. Не начинать 11.28/11.26.2.

Reuse/Consistency: [карта ресурсов](../../docs/architecture/systems/RESOURCE_BUDGET.md),
[действующий контракт бюджета](../../docs/architecture/contracts/CACHE_SCHEDULER.md#4-общий-бюджет-управляемой-памяти-вариант-c),
заголовки, реализации, все вызовы и тесты проверены адресным Git-поиском.
Используем существующих владельцев ResourceBudget и ProcessMemoryStats;
нового механизма, потоков, зависимостей или цикла review/dependency нет.
Независимая приёмка P7 остаётся отдельным незакрытым этапом.

## Acceptance Criteria

- AC-01: неизменны значения лимитов, admission/RAII, invalid-request и
  bounded profiling; сохранены прежние unit-тесты и проверки полей procfs.
- AC-02: устранены 15 исходных блокирующих диагностик tidy и замечание
  format без изменения конфигурации/исключений; штатный format без замечаний
  в изменённых файлах.
- AC-03: GCC и Clang собирают изменённые реализации с проектными warning
  flags; локальная целевая smoke-проверка проходит на обоих.
- AC-04: после отдельного разрешения полный Standard CI на опубликованном
  кандидате: GCC/Clang и реальные CTest, clang-tidy, Cppcheck, ASan/UBSan,
  TSan; результаты format и Lizard учтены согласно действующей политике.
  Сохранить точные SHA, job ID, профиль, evidence и ограничения; без
  ослабления gates. Только после приёмки и полномочия закрыть TODO.

## Progress

История двух первых повторных прогонов сохранена в evidence: первый FAIL
на Cppcheck; второй PASS по Standard CI с пятью format-замечаниями.
Кандидат `a30476f70bbed4ee6cb83f8bfe39dcb9a8d183e0` включает только
форматирование выражения accumulate поверх предыдущего checkpoint.
Повторный запуск `ce414d3822434e0db89e411dc994ac05` прошёл проверки
IQScope, но завершился общим FAIL при запуске отдельного Ubuntu 22.04
binary-build workflow на несовместимом worker (отсутствие нужного act image,
по уточнению владельца). Этот workflow не является Standard CI gate TODO_001.
Повторный GDI CI `f18c48b3bf6344daa0f4072338efd1b9`, явно нацеленный
на `.github/workflows/ci.yml`, завершился PASS без format-замечаний.

## Result

2026-12-16: владелец явно принял задачу («хорошо, принимаем»).
Принята точная опубликованная ревизия
`a30476f70bbed4ee6cb83f8bfe39dcb9a8d183e0`, все AC-01–AC-04 и три
обязательных gates PASS; [проверка и ограничения](evidence/ACCEPTANCE.md).
Задача CLOSED. Закрытие касается исправления Standard CI ResourceBudget,
а не интеграции ResourceBudget в Cache/Scheduler, P7 или сборки Ubuntu 22.04.

## Evidence

- [Финальная приёмка и Standard CI](evidence/ACCEPTANCE.md).
- [Исходный результат и диагностика](evidence/ORIGINAL_CI.md).
- [Первый повторный Standard CI](evidence/CI_RETRY_1.md).
- [Второй повторный Standard CI](evidence/CI_RETRY_2.md).
- [Локальная проверка кандидата и рецепт](evidence/LOCAL_SMOKE.md).
- [Предыдущие локальные проверки и границы применимости](../../docs/history/PROGRESS.md#базовая-реализация-resourcebudget).
