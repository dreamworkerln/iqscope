# Document templates

Копировать только нужный шаблон в целевой проект, переименовать и заполнить,
удалив инструкции в угловых скобках. Шаблон не является фактическим evidence.
Для совмещённых L2/L3 оставить один H1, вставить адресуемый `## L2 <id>`
из SYSTEM_CARD, затем отдельный `## L3 ...` с нормативной частью спецификации.
L2 ссылается на anchor L3, а не на весь файл. При общем scope достаточно
одного набора статусов из L2; при независимом L3 и нескольких L2 сохранять
отдельный document-level набор L3. См. правила в [DOCUMENTATION](../starter/docs/development/DOCUMENTATION.md).

| Template | Destination |
| --- | --- |
| [SYSTEM_CARD](SYSTEM_CARD.md) | docs/architecture/systems/NAME.md |
| [SPECIFICATION](SPECIFICATION.md) | docs/architecture/specifications/NAME.md |
| [CONTRACT](CONTRACT.md) | docs/architecture/contracts/NAME.md |
| [ADR](ADR.md) | docs/adr/ADR-NNN-topic.md |
| [REQUIREMENT](REQUIREMENT.md) | docs/requirements/NAME.md |
| [FORMAT](FORMAT.md) | docs/formats/NAME.md |
| [TODO](TODO.md) | todos/TODO_NNN_NAME/TODO.md |
| [PLAN](PLAN.md) | TODO.md или supplementary plan в том же каталоге; milestone plan при отдельном назначении |
| [REVIEW](REVIEW.md) | reviews/REVIEW_NNN_NAME/REVIEW.md |
| [REVIEW_INVENTORY](REVIEW_INVENTORY.md) | REVIEW_INVENTORY.md при явной активации |
| [REVIEW_REQUEST](REVIEW_REQUEST.md) | external review package / request |
| [REVIEW_RESPONSE](REVIEW_RESPONSE.md) | external review package / response |
| [REVIEW_PACKAGE_MANIFEST](REVIEW_PACKAGE_MANIFEST.json) | package transport manifest; заполнить фактические поля |
| [EXPERIMENT_RECIPE](EXPERIMENT_RECIPE.md) | README.md внутри experiment recipe или reusable tests/tools |
| [EVIDENCE](EVIDENCE.md) | compact record в TODO/REVIEW/evidence или общее evidence |
| [MIGRATION_MAP](MIGRATION_MAP.md) | migration task materials или согласованная отдельная рабочая карта |

Пустой TODO_INVENTORY уже в starter. Не создавать фиктивные records или
REVIEW_INVENTORY до активации. Перед использованием заполнить template
placeholders, убрать неиспользуемые sections. REVIEW_PACKAGE_MANIFEST —
пример transport manifest, не отдельный обязательный CLI schema; для
проверки внешнего хранилища использовать общий evidence locator/manifest.
Полные run/logs и оригинальные внешние review packages — вне Git.

После добавления документа зарегистрировать его в соответствующем индексе,
проверить ссылки, статусы и соответствие исходникам. Не сохранять шаблонные
поля как якобы действительные значения.
