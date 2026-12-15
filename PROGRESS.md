# Состояние IQScope

Ветка `dev` — пилот P7, документация и инструменты.
Исходный `master`: `2f7a797d21a5edbb207d7bce93dae177fb9cacfa`.
Методология: `b8a530453f0d472b8199feb31d10aeb9dd675632`. Точный текущий checkout: `git rev-parse HEAD`.

## Active Work

[TODO_001](todos/TODO_001_RESOURCE_BUDGET_CI/TODO.md): исправления реализованы.
[Второй повторный Standard CI](todos/TODO_001_RESOURCE_BUDGET_CI/evidence/CI_RETRY_2.md)
на `09a542952017c0425ee79d6d3bd90e7b0f3b4c24` — PASS, verified: true.
Остались пять неблокирующих format-диагностик; AC-02 требует чистого
форматирования, общий verification FAIL. Независимая приёмка миграции P7
остаётся открытой: [карта и проверки](docs/migration/P7.md).

## Next Action

Исправить форматирование выражения accumulate в ResourceBudgetTest.cpp,
подтвердить чистый format на актуальном кандидате; новый GDI CI только по
отдельному заданию. Пройти приёмку TODO_001 до перехода к 11.28 BuildInfo/Self
Benchmark или 11.26.2 Typed Cache/LRU/CacheLease согласно
[сохранённому порядку](docs/history/CONTINUE.md). Не считать P7 принятым
по структурным проверкам.

[Предыдущие проверки, SHA, результаты и ограничения](docs/history/PROGRESS.md).

## Текущее состояние (2026-12-12)

[Открыть раздел](docs/history/PROGRESS.md#текущее-состояние-2026-12-12)

### Базовая реализация ResourceBudget

[Открыть раздел](docs/history/PROGRESS.md#базовая-реализация-resourcebudget)

### Предыдущее завершение архитектурного согласования

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-завершение-архитектурного-согласования)

### Предыдущее согласование shutdown и диагностики 1–5

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-согласование-shutdown-и-диагностики-15)

### Предыдущее согласование ROI-1–4

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-согласование-roi-14)

### Предыдущее согласование вопросов 6–9 и ROI-workflow

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-согласование-вопросов-69-и-roi-workflow)

### Предыдущее согласование вопросов 1–5 (2026-12-12)

[Открыть раздел](docs/history/PROGRESS.md#предыдущее-согласование-вопросов-15-2026-12-12)

### Предыдущие результаты (2026-12-11)

[Открыть раздел](docs/history/PROGRESS.md#предыдущие-результаты-2026-12-11)

## История проектирования

[Открыть раздел](docs/history/PROGRESS.md#история-проектирования)
