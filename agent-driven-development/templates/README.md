# Document templates

Копировать только нужный шаблон в целевой проект, переименовать и заполнить,
удалив инструкции в угловых скобках. Шаблон не является фактическим evidence.
Для L2/L3 в одном файле использовать обзор из SYSTEM_CARD в начале SPECIFICATION.

| Template | Destination |
| --- | --- |
| [SYSTEM_CARD](SYSTEM_CARD.md) | docs/architecture/systems/NAME.md |
| [SPECIFICATION](SPECIFICATION.md) | docs/architecture/specifications/NAME.md |
| [CONTRACT](CONTRACT.md) | docs/architecture/contracts/NAME.md |
| [ADR](ADR.md) | docs/adr/ADR-NNN-topic.md |
| [REQUIREMENT](REQUIREMENT.md) | docs/requirements/NAME.md |
| [FORMAT](FORMAT.md) | docs/formats/NAME.md |
| [PLAN](PLAN.md) | docs/plans/active/NAME.md |
| [EVIDENCE](EVIDENCE.md) | docs/progress/NAME.md |
| [MIGRATION_MAP](MIGRATION_MAP.md) | temporary migration record / docs/progress |

После добавления документа зарегистрировать его в соответствующем индексе,
проверить ссылки, статусы и соответствие исходникам. Не сохранять шаблонные
поля как якобы действительные значения.
