# Documentation contract

## Progressive disclosure

| Level | Purpose | Typical location |
| --- | --- | --- |
| L0 | Mandatory agent rules and routing | AGENTS.md |
| L1 | Overview, dependencies, capability search | ARCHITECTURE, SYSTEM_MAP |
| L2 | Short system card: what exists, owner, reuse, status | systems/ or spec overview |
| L3 | Precise required behavior, algorithms, invariants | specifications/, contracts/ |
| L4 | Actual behavior and verification evidence | source, tests, reports |

Это логические представления, не обязательная глубина директорий. Не создавать
две независимые копии контракта. Если короткой карточки достаточно для навигации,
не читать детальную спецификацию несвязанного механизма; для изменений поведения
обязательно открыть нормативный контракт и затронутые межмодульные ограничения.
ADR, requirements, TODO, REVIEW, планы и history — отдельные связанные категории, не уровни.

## Single source of truth

- AGENTS + development: как работать; requirements: что должна делать система.
- Specification: как обязана работать подсистема; cross-cutting contract:
  общие нормы и их область применения. У каждого правила/значения один
  канонический нормативный источник, остальные документы ссылаются на него.
- ADR: почему выбрано решение, альтернативы и последствия, историческое
  значение допустимо с явным статусом. Accepted ADR не меняется молча;
  изменение утверждённого контракта требует согласованного решения.
- Map/card: поиск, owner, интерфейс, границы и текущая доступность, не второй
  источник конфигурации. Source/test: фактическое поведение; evidence:
  что проверено. ROADMAP — стратегия; TODO — задачи, планы, AC, gates и work status;
  REVIEW — scoped assessment конкретного состояния, findings/verdict. Inventory —
  производные таблицы, ручной порядок TODO не дублирует backlog. PROGRESS —
  ближайший handoff. [TODO policy](TODO_MANAGEMENT_POLICY.md),
  [review policy](REVIEW_MANAGEMENT_POLICY.md), [evidence policy](EVIDENCE_POLICY.md).
  Не создавать параллельные docs/plans и docs/progress для задач; отдельная
  общепроектная история допустима при самостоятельном назначении.

Код не отменяет утверждённый контракт, контракт не доказывает наличие кода.
При расхождении указать нормативный и фактический источники, scope, severity,
неопределённость, план исправления или запрос согласования. Не скрывать
противоречие редактированием индекса. Документировать явное supersession.

## Independent statuses

Для карточки/спецификации фиксировать применимый scope и три отдельных поля:

| Axis | Allowed values |
| --- | --- |
| Design | Draft / Accepted / Superseded / Deprecated |
| Implementation | Planned / Partial / Implemented |
| Verification | Not tested / Partial / Failed / Verified |

Verified означает только указанную проверку для указанной версии, окружения
и scope; не универсальную приёмку. Если версия, тест или режим не проверены,
явно указать это; история старого PASS не доказывает текущий PASS. Draft не
обозначает разрешение на реализацию; Accepted не означает Implemented.
Для разных режимов/профилей проверки можно хранить отдельные строки evidence.
На этапе инвентаризации неизвестный статус не угадывать; зафиксировать как
неоценённый в карте и определить применимый scope до создания карточки.

Architecture status axes выше не заменять TODO или REVIEW enums: три
предметные модели независимы. Утверждённая архитектурная норма не должна
оставаться только в тексте задачи или ревью.

## ADR lifecycle

Уникальный стабильный ID; сохранить исторические даты и содержание. В новом
ADR записывать context, alternatives, decision, rationale, consequences,
requirements/spec links. Status: Draft, Accepted, Superseded, Deprecated.
При Superseded — явная ссылка на замену, обратная связь там, где применимо.
Не оформлять каждый небольшой implementation detail как архитектурное решение.

## Maintenance

При изменении поведения проверить affected specs/contracts, map/card, requirements,
ADR (если изменено решение), tests и status/evidence. Обновлять в том же
изменении. Новые документы индексировать, использовать относительные ссылки,
понятные stable headings/IDs, source/test anchors. Ссылаться на точные ревизии
результатов, не переносить полные логи в PROGRESS. Удалять obsolete ссылки,
но сохранять историю согласований. Разбивать длинный документ по смысловым
границам, не по формальному числу строк.

Ориентиры: AGENTS 5–10 КиБ, ARCHITECTURE 100–250 строк, SYSTEM_MAP 50–150,
ROADMAP 100–200, PROGRESS 80–150, индекс 50–100. Не жёсткие лимиты; не терять
критические правила ради размера. Реальные лимиты автоинструкций зависят от
агента и конфигурации. Проверять загружаемый объём практически.

Механическая проверка `python3 tools/docs.py check` и предметные проверки
TODO/REVIEW (доступность см. project README) не заменяют
semantic review, проверку исходников и доказательств. Включение в CI —
согласно отдельному согласованию проекта.
