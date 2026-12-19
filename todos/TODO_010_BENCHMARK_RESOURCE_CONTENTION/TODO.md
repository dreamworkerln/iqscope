# Self Benchmark: конкуренция ResourceBudget

## Metadata

```json
{
  "id": "TODO_010",
  "title": "Self Benchmark: конкуренция ResourceBudget",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "self-benchmark", "action": "EXTEND"},
      {"id": "resource-budget", "action": "REUSE"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Измерить параллельный reserve/release общего ResourceBudget на 1, 2 и 4 потоках в профиле Quick.

## Scope

Расширить Quick отдельным сценарием ResourceBudget Contention по
[контракту 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md).
В каждой конфигурации потоки работают с одним изолированным экземпляром
ResourceBudget, без выделения полезной нагрузки. Сравнить 1, 2 и 4 потока
при одинаковом числе попыток, размере запроса и лимите. Отдельно
показать выданные резервы, отложенные и отклонённые запросы.

## Acceptance Criteria

- AC-01: Сценарий выбирается в Quick, совместим с существующими сценариями,
  использует фоновые потоки и поддерживает отмену.
- AC-02: Отчёт показывает параметры и фактическую пропускную способность
  отдельно для 1, 2 и 4 потоков. Подготовка потоков и прогрев вне замера.
- AC-03: Сохраняются фактические счётчики попыток, выданных, отложенных
  и отклонённых резервов. При отмене сохраняется выполненная часть.

## Progress

Владелец согласовал запуск измерения конкуренции следующим шагом.
Реализован Quick ResourceBudget Contention. Конфигурации используют общий
лимит 8 КиБ и запрос 4 КиБ. На конфигурацию — отдельный прогрев и
шесть серий по 160 000 попыток. Отложенные попытки не повторяются
автоматически. Тесты, запуск Benchmark и CI не выполнялись.

## Architecture Coverage

Инкремент расширяет механизм [Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark)
из [карты L1](../../docs/architecture/SYSTEM_MAP.md#mechanisms).
Переиспользуется производственный [ResourceBudget](../../docs/architecture/systems/RESOURCE_BUDGET.md).
Поведение измерений и отчётности описано в
[контракте 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md).

L4: [параллельное измерение](../../src/app/BenchmarkContention.cpp),
[диалог](../../src/app/BenchmarkDialog.cpp) и
[отчёт](../../src/app/BenchmarkReport.cpp).
