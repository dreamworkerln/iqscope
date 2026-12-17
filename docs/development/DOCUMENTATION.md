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
На этапе инвентаризации неизвестный статус не угадывать; зафиксировать
неопределённость в отчёте ревизии и установить scope до регистрации записи.

Architecture status axes выше не заменять TODO или REVIEW enums: три
предметные модели независимы. Утверждённая архитектурная норма не должна
оставаться только в тексте задачи или ревью.

Связи ADR ↔ TODO типизированы (IMPLEMENTS, AFFECTED_BY, PROPOSES_CHANGE,
VERIFIES), многие-ко-многим, с конкретным scope и каноническими metadata
в TODO. Обратный поиск включает active/archive, не дублировать ручной реестр
в ADR. При supersession проверить затронутые задачи и текущие контракты;
не переписывать историю и не выводить реализацию ADR из CLOSED TODO.
См. [TODO policy](TODO_MANAGEMENT_POLICY.md#architecture-coverage-and-adr-traceability).

## Architecture coverage: L1–L4

Самостоятельный механизм — значимая единица ответственности, контракта,
ownership, lifecycle или reuse, не автоматически класс/файл/ADR/TODO.
Если другой агент должен знать о ней при проектировании или переиспользовании,
представить её в SYSTEM_MAP. Sub-elements описывать в существующем owner,
если отдельный механизм не обоснован. До реализации нового механизма
зарегистрировать L1, начальный L2 и применимый L3; принятые контракты и
полномочия нужны до изменения кода. При обнаружении нового механизма во время
работы сначала согласовать и зарегистрировать его, затем продолжать.

L1: один раздел `## Mechanisms`, таблица `ID | Mechanism / aliases |
Owner / boundary | Implementation | L2`. Пустой проект — header/separator
без фиктивной строки. ID — lowercase ASCII (`resource-budget`), начинается
с буквы, затем буквы/цифры/дефис между непустыми группами. Уникален и стабилен.
Implementation совпадает с L2, L2 — относительная ссылка на `## L2 <id>`
с anchor `#l2-<id>`. Не дублировать все L3/L4 ссылки в карте.

L2: четыре поля `Design`, `Implementation`, `Verification`, `Scope` до
первого подраздела уровня 3. Обязательные непустые подразделы:
`Purpose and capabilities`, `Owner and boundaries`, `Interfaces`,
`Reuse / extension points`, `Architecture references`; для Partial также
`Implementation scope` (реализованное и оставшееся). В последнем разделе
таблица `Role | Reference` с ролями Specification, Source, Tests, Evidence,
ADR. Один target на строку, несколько строк роли допустимы. Не смешивать
ссылки с sentinel. `None: причина` — результата/артефакта нет;
`N/A: причина` — обоснованно неприменимо. Не подменять отсутствие доступа
или незнание N/A. Все typed links ведут к существующим локальным файлам,
не к директориям, без выхода за root и symlink. L3 — нормативный документ
(не index); L2/L3 могут находиться в одном файле, но ссылка L3 указывает
на отдельный адресуемый раздел вне L2. Общий L3 для нескольких механизмов
допустим. Standalone L3 сохраняет собственные три поля статусов, combined
одного scope может использовать L2-поля; для независимого L3 и нескольких
L2 нужны document-level статусы L3.

| Role | Planned | Partial / Implemented |
| --- | --- | --- |
| Specification | Link | Link |
| Source | None или обоснованный N/A | Link |
| Tests | Link / None / N/A | Link / None / N/A |
| Evidence | Link / None | Link при Partial / Failed / Verified verification, иначе None допустим |
| ADR | Link / N/A | Link / N/A |

Planned имеет Verification: Not tested. Verified требует evidence и Tests
link либо обоснованный N/A с альтернативным методом проверки. Tests None
при существующей реализации и не Verified — WARNING, не разрешение
пропускать обязательные тесты. Source/Tests — конкретные артефакты, Evidence —
compact Markdown с target/scope/result/limits. ADR — каноническая запись.
Не создавать фиктивные ссылки или результаты. Формальная проверка не доказывает
семантическую полноту и фактическую реализацию.

Retired: необязательный `## Retired mechanisms`, таблица `ID | Reason |
Historical record | Replacement`; сохранить ID, основание, локальный
исторический документ и successor ID или `N/A: причина`. Replacement не
образует цикл. Не переиспользовать retired ID, не требовать существующего
Source/Test для удалённого механизма. Deprecated/Superseded, но ещё
существующий в коде, остаётся в действующем реестре с реальным scope.

## Normative coverage and L0 routes

Канонический вход — [AGENTS](../../AGENTS.md). Наличие файла, доступность из
другого entrypoint и наличие неиспользуемого reference definition не означают
достижимость из L0. До операции выбрать применимый сценарий в [PLAYBOOK](PLAYBOOK.md),
прочитать его Required reading и общий checkpoint, соблюдать условия и полномочия.
При отсутствии, недоступности или конфликте обязательных инструкций остановить
затронутую операцию, указать blocker и согласовать восстановление; разрешённая
диагностика и предварительные предложения в чате регулируются
[WORKFLOW](WORKFLOW.md). Не выдумывать workflow или права.

Универсальный обязательный минимум P7/1 независимо задан в checker: AGENTS,
PROGRESS, ROADMAP, TODO_INVENTORY, docs/README, ARCHITECTURE, REQUIREMENTS,
GLOSSARY, SYSTEM_MAP, indexes systems/specifications/contracts/adr/requirements/
formats/references, development index и его документы DOCUMENTATION, WORKFLOW,
PLAYBOOK, TOOLING, TODO_MANAGEMENT_POLICY, REVIEWER, REVIEW_MANAGEMENT_POLICY,
EVIDENCE_POLICY, BUILD, TESTING, PERFORMANCE. REVIEW_INVENTORY обязателен при
активации Review Management (inventory либо records); отсутствие в неактивном
starter допустимо. BUILD/TESTING/PERFORMANCE сохраняются даже при пока
ненастроенном проекте; явно указать состояние и путь согласования.

AGENTS имеет прямые действительные Markdown link uses к PROGRESS, ROADMAP,
TODO_INVENTORY, docs/README, SYSTEM_MAP и восьми общим development policies
(DOCUMENTATION, WORKFLOW, PLAYBOOK, TOOLING, TODO_MANAGEMENT_POLICY, REVIEWER,
REVIEW_MANAGEMENT_POLICY, EVIDENCE_POLICY). Остальные обязательные документы
достижимы через индексы. docs/README ссылается на основные представления и
обязательные indexes; development index — на все обязательные development
документы; SYSTEM_MAP — на три architecture indexes. Индексы systems,
specifications, contracts и ADR включают соответствующие файлы/представления
своих каталогов; совмещённый L2/L3 не требует дублирования записи. Представления
вне этих каталогов адресуются через SYSTEM_MAP/L2, не перемещаются ради checker.

В AGENTS `## Project normative routes` с таблицей `Scope | Required document`:
условие применимости и одна действительная локальная Markdown-ссылка на строку.
Пустой starter — header/separator. Правила, уже записанные в AGENTS, не требуют
дублирования. Проектные нормативы не отменяют универсальный минимум. Не считать
наличие маршрута разрешением выполнить любую описанную операцию. WF-21 сопоставляет
проектные декларации с фактическим стеком и baseline, включая удалённые записи.

PLAYBOOK содержит таблицу выбора `Запрос / ситуация | Сценарий`, ровно одну
ссылку на каждый `## WF-NN Title` с label WF-ID и точным anchor. Минимум WF-01–21,
дополнительные WF-22+ по той же схеме. Обязательные непустые H3: Trigger,
Required reading, Preconditions, Permissions, Procedure, Checkpoints, Result,
Exceptions. Required reading содержит реальные локальные link uses на применимые
нормативы; общий checkpoint можно связать ссылкой. Ссылки только в примерах,
комментариях или definitions без use не создают маршрута.

Checker проверяет формальный минимум, прямые связи, индексы, достижимость из
AGENTS и структуру WF. Обязательные маршруты ведут к локальным regular Markdown
files, без directory fallback, symlink или выхода за root. Недоступность проверки
не означает отсутствия объекта; ERROR/SKIPPED по [TOOLING](TOOLING.md). Семантика
инструкций, полнота проектных деклараций и фактическое исполнение проверяются
агентом, в том числе [WF-21](PLAYBOOK.md#wf-21-architecture-and-documentation-audit).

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
