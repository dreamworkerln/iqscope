# Разбор CI FAIL ResourceBudget

## Metadata

```json
{
  "id": "TODO_001",
  "title": "Разбор CI FAIL ResourceBudget",
  "design": "DRAFT",
  "execution": "OPEN",
  "verification": "NOT_RUN",
  "created": "2026-12-15",
  "updated": "2026-12-15"
}
```

## Description

Первый продуктовый пункт после миграции по
[согласованному порядку работ](../../docs/history/CONTINUE.md).
Владелец сообщил FAIL Standard CI job `d80a4f3d39a74306acfa966af2caad81`
для `76092b740de5c8d90aa0e85172963e4b99bbeb95`. Артефакты и причина FAIL
пока не исследованы. Разобрать причину, согласовать scope и критерии исправления,
затем повторить штатный CI по отдельному разрешению. Связь с работами 11.28 и
11.26.2 зафиксирована в [дорожной карте](../../ROADMAP.md).

## Evidence

- [Исходное сообщение FAIL и локатор GDI](../../docs/history/PROGRESS.md#текущее-состояние-2026-12-12).
- [Локальные проверки ResourceBudget и границы их применимости](../../docs/history/PROGRESS.md#базовая-реализация-resourcebudget).
