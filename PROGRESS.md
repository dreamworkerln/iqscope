# Состояние IQScope

Ветка `dev` — пилот P7, документация и инструменты.
Исходный `master`: `2f7a797d21a5edbb207d7bce93dae177fb9cacfa`.
Методология: `b8a530453f0d472b8199feb31d10aeb9dd675632`. Точный текущий checkout: `git rev-parse HEAD`.

## Active Work

[TODO_001](todos/TODO_001_RESOURCE_BUDGET_CI/TODO.md): диагноз исходного CI FAIL
зафиксирован, исправления ResourceBudget/ProcessMemoryStats реализованы.
[Первый повторный Standard CI](todos/TODO_001_RESOURCE_BUDGET_CI/evidence/CI_RETRY_1.md)
подтвердил GCC/Clang, format и tidy, но завершился FAIL на Cppcheck.
Исправлено ручное суммирование в тесте. Полная приёмка не выполнена.
Независимая приёмка миграции P7 остаётся открытой:
[карта и проверки](docs/migration/P7.md).

## Next Action

Подтвердить публикацию кандидата через GDI receipt, запустить согласованный
повторный Standard CI `full` для TODO_001 на опубликованном SHA, разобрать
результаты и пройти приёмку. До её завершения не переходить к
11.28 BuildInfo/Self Benchmark или 11.26.2 Typed Cache/LRU/CacheLease согласно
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
