# Repository-native task management — D11–D27

Дата обсуждения: 2026-12-12. Статус: направление согласовано к документированию;
проект дополнения к пилотному шаблону 0.1 (D1–D10), не реализованный контракт
инструментария. Окончательная детализация и реализация TODO-модели — следующий
этап. Документ сохраняет содержание обсуждения для продолжения без истории чата.
Пока не является действующей TODO-политикой хост-проекта.

## Цель и основания

Хранить инженерные задачи, их зависимости, критерии приёмки, состояние и
доказательства непосредственно в Git checkout. Уменьшить обязательный контекст
агента, исключить повторное создание задач и повторное выполнение закрытой
работы. Архитектурная документация D1–D10 остаётся самостоятельной: требования
описывают необходимое поведение, specifications/contracts — действующую норму,
ADR — причины архитектурного выбора, SYSTEM_MAP/cards — возможности и владельцев,
код/тесты/evidence — фактическую реализацию и проверку. TODO описывает работу по
изменению системы, а не заменяет её постоянную спецификацию.

### Опыт LoRa Chatter

Изучены документы ветки `dev_chat_binary` в `dreamworkerln/lora-sack-protocol`:
[TODO policy][chatter-policy], [inventory][chatter-inventory],
[PROGRESS][chatter-progress], [каталог todos][chatter-todos], задачи
[038][chatter-038], [045][chatter-045], [046][chatter-046], [047][chatter-047].
Полезны стабильные ID, явные scope/non-goals, implementation/validation gates,
exact revisions, тематические details/evidence, отдельный компактный PROGRESS.

Наблюдения по выборке на 2026-12-12 (не аудит всех задач/firmware):

- 46 нумерованных задач, последний TODO_047; TODO_018 ранее использован и
  не переиспользуется (согласно inventory). Сохранять такие исторические ID.
- PROGRESS — 96 строк, policy — 739, inventory — 1279; короткие TODO_046/047
  — 40/107, TODO_045 — 290, TODO_038 — 656 строк. Inventory снова стал
  монолитом: старые планы, review, эксперименты и статусы смешаны с реестром.
- TODO_038 закрыт в ограниченном scope 2026-12-07; начало inventory это отражает,
  но старый `Current next-action order` требует его выполнения, PROGRESS от
  2026-11-24 отстаёт. TODO registry заканчивается на 045, хотя 046/047 уже есть.
  Это конкретные примеры риска дублирования статусов и устаревших указаний.
- TODO_038_DETAILS полезен для больших задач, но не устраняет накопление истории
  в основном файле, если текущая карточка не отделена от dated checkpoints.

Вывод: перенять принципы, не копировать существующие файлы как готовую политику.
IQScope и Chatter пока не мигрировать; переносить Chatter только по отдельному
заданию после пилота IQScope, сохранив TODO-ID и исходные evidence.

### Сравнение внешних подходов

Результат изучения документации проектов, не benchmark и не практический тест
их CLI. См. также [REFERENCES](REFERENCES.md).

| Источник | Полезные идеи | Что не вводим как обязательную зависимость |
| --- | --- | --- |
| [Backlog.md](https://github.com/MrLesk/Backlog.md) | Markdown-записи, metadata, dependencies, milestones, AC/DoD, поиск и архив | Полный CLI/MCP/Kanban |
| [OpenSpec](https://github.com/Fission-AI/OpenSpec) | Действующие specs отдельно от предложений, design/tasks изменений и архива; перенос принятого контракта в постоянную документацию | Фиксированный framework изменения specs |
| [GitHub Spec Kit](https://github.com/github/spec-kit) | Constitution → Specify → Plan → Tasks → Analyze → Implement; анализ согласованности и трассировка | Обязательный набор команд и отдельные артефакты на каждый мелкий fix |
| [Beads](https://github.com/gastownhall/beads) | Граф задач, ready с учётом зависимостей, устойчивые ID для параллельной работы | Dolt/сервер/распределённая координация |
| [TASKS.md](https://github.com/tasksmd/tasks.md) | Checklist для мелких шагов, различение зависимостей и внешних blockers | Один общий монолит задач |
| [git-bug](https://github.com/git-bug/git-bug) | Offline-first задачи рядом с Git | Специальный storage в Git objects |
| [GitHub Issues](https://docs.github.com/en/issues/tracking-your-work-with-issues/learning-about-issues/quickstart) | Milestones, подзадачи, зависимости, collaboration | Необходимость внешнего сервиса для чтения состояния |

Собственная лёгкая модель: Markdown + Git + стандартная библиотека Python.
Внешние issue trackers, RAG, БД, MCP, web UI, агентный планировщик могут быть
опциональной будущей интеграцией, не вторым каноническим хранилищем.

## Реестр проектных решений D11–D27

Номера продолжат D1–D10 и не заменяют ADR проекта. Формулировки фиксируют
содержание согласуемого дополнения; реализация и окончательная проверка впереди.

| ID | Решение |
| --- | --- |
| D11 | Repository-native TODO Management: задачи живут рядом с кодом |
| D12 | Постоянные TODO-ID, без перенумерации/повторного использования |
| D13 | ROADMAP — стратегия; TODO — задачи; PROGRESS — оперативная сводка |
| D14 | Компактный генерируемый TODO_INVENTORY из канонических metadata задач |
| D15 | Implementation и validation независимы; написанный код не равен закрытой задаче |
| D16 | Exact revision/evidence discipline и точный scope проверки |
| D17 | Декомпозиция больших TODO, история и архив с сохранением ID |
| D18 | Механическая проверка целостности TODO-системы |
| D19 | Общий Definition of Done плюс индивидуальные Acceptance Criteria |
| D20 | Независимые design, execution, verification, scheduling |
| D21 | Граф обязательных зависимостей, вычисляемый Ready state |
| D22 | Task Deduplication Gate перед созданием новой задачи |
| D23 | Постоянная архитектура отдельно от проектных материалов изменения |
| D24 | Анализ согласованности требований, архитектуры, задач до реализации |
| D25 | Координация параллельных агентов и выдачи ID |
| D26 | Один лёгкий CLI tasks.py, дополнительно к check_docs.py |
| D27 | Техническая готовность задачи не означает разрешения на её выполнение |

## Целевая структура и authority

Дополнение к структуре D1–D10; ниже только новые/затронутые элементы.

```text
project/
  AGENTS.md
  ROADMAP.md
  PROGRESS.md
  TODO_INVENTORY.md
  todos/
    TODO_001_SHORT_STABLE_NAME.md
    TODO_002_LARGE_TASK.md
    TODO_002_DETAILS/
      README.md
      DESIGN.md
      IMPLEMENTATION.md
      VALIDATION.md
    evidence/
    archive/
  docs/
    README.md
    architecture/                 # D1–D10 остаются
    adr/
    development/
      TODO_MANAGEMENT_POLICY.md
      WORKFLOW.md
      TESTING.md
      PERFORMANCE.md
  tools/
    check_docs.py
    tasks.py
```

Никаких обязательных пустых директорий или фиктивных записей. Политика в
`docs/development/` вместо корня Chatter; PROJECT_ROOT определяется явным
корнем проекта, не каталогом policy. Учитывать самостоятельные подпроекты.
`docs/plans/` и `docs/progress/` из 0.1 пересмотреть: детальные планы задач,
история и checkpoints живут вместе с TODO/evidence; не создавать параллельный
backlog. Общепроектные планы/история допустимы только при отдельном назначении,
без второго источника статусов. Перед удалением/переносом сохранять уникальные
факты и ссылки.

| Артефакт | Каноническая ответственность |
| --- | --- |
| AGENTS / development rules | Правила работы, разрешения, навигация, общий DoD |
| ROADMAP | Стратегические milestone/release цели и крупные зависимости |
| TODO records | Идентичность, metadata статуса, scope, task dependencies, приоритет, индивидуальные AC/gates, evidence |
| TODO_INVENTORY | Производная компактная таблица; отдельная ручная секция согласованного next-action order со ссылками на ID |
| PROGRESS | Перезаписываемая сводка активных workstreams, blockers, недавнего точного checkpoint и ближайших согласованных действий; ссылки, не второй реестр/лог |
| Details/evidence | Подробный план, dated findings, история, тесты, exact revisions и immutable отчёты |
| Requirements/specifications/ADR | Действующие требования/контракты и обоснования; не task status |

Inventory не редактирует статус вручную и не копирует историю. Генератор не
переписывает пользовательский порядок работ и не выбирает следующий приоритет.
При росте числа задач — компактный активный вид и доступная навигация по
архиву/милestones; решение о разбиении индекса после практического измерения.
PROGRESS обновлять при значимых checkpoints, а не автоматически при каждом
сообщении. До перезаписи сохранить уникальные сведения в TODO/evidence;
снимок Git датирован и не подтверждает будущий checkout. Несколько workstreams
или отсутствие активной задачи допустимы.

## TODO record и ID

Формат имени `TODO_<NNN>_<SHORT_STABLE_NAME>.md`. ID не зависит от приоритета,
ветки или статуса. Для обычной последовательной работы новый номер выдаётся
после сверки актуального основного ref с активными, архивными и исторически
использованными ID. Не устранять дырки. Для параллельных веток — согласовать
выделение номеров/диапазонов; проверять конфликты перед интеграцией. Назначение
исполнителя не lock. Если ID был выдан и запись исчезла, номер остаётся
занятым; способ учёта резервов/удалённых legacy ID уточнить перед CLI.

Минимальные metadata: ID, title, milestone (если применимо), design,
execution, verification, priority (по политике проекта), hard dependencies,
явный blocker/deferral при наличии, updated. Пример только концептуальный:

```yaml
id: TODO_002
title: ResourceBudget
milestone: CACHE_SCHEDULER
design: ACCEPTED
execution: IMPLEMENTED
verification: FAIL
priority: P1
depends_on:
  - TODO_001
updated: 2026-12-12
```

Не утверждает номер задачи IQScope. Реальный формат metadata выбрать до
реализации: ограниченный явно описанный формат (например, JSON в Markdown или
плоские поля) без внешнего YAML parser; не изобретать неполный YAML-парсер.
Не хранить вычисляемый scheduling вручную как второй источник истины.

Структура тела: purpose/problem, current/target behavior, scope/non-goals,
constraints/invariants, ссылки requirements/ADR/spec/contracts, reuse review,
implementation plan/checklist, AC, validation gates, findings, limitations,
exact checkpoints/evidence, follow-ups. Для небольшого исправления допускается
компактный вариант; крупная задача содержит актуальную карточку и отдельные
нумерованные/датированные details/evidence. Не превращать каждый шаг checklist
в независимый TODO; новая задача — отдельный scope, owner или acceptance.

## Независимые состояния

| Ось | Значения (проект модели) |
| --- | --- |
| Design | DRAFT, ACCEPTED |
| Execution | OPEN, IN_PROGRESS, PARTIAL, IMPLEMENTED, CLOSED, CANCELLED, SUPERSEDED |
| Verification | NOT_RUN, PARTIAL, PASS, FAIL, INCONCLUSIVE |
| Scheduling (вычисляемая) | READY, WAITING, BLOCKED, DEFERRED |

Ось design задачи не является статусом ADR (у ADR отдельный lifecycle).
Implementation статусы системных карточек L2/L3 также не подменяют task execution.
`CLOSED` — все обязательные AC/DoD/gates пройдены в согласованном scope; при FAIL
задача не закрывается. Для `IMPLEMENTED + FAIL` нужен fix, не повтор всей
реализации. Состояние `PARTIAL` требует указать выполненный и оставшийся scope.
`SUPERSEDED` — ссылка на замену; `CANCELLED`/`DEFERRED` — явная причина.
Закрытые задачи сохраняются, могут перемещаться в archive с прежними ID.
Решить отдельно правила reopening, отмены, удовлетворения зависимости от
заменённой задачи, пустых/неприменимых gates и terminal scheduling. Не считать
автоматически отменённую/заменённую задачу выполненной prerequisite.

Hard dependency отличать от рекомендованного порядка и внешнего блокера
(разрешение, оборудование, данные, внешний сервис). Проверять ссылки и циклы
обязательных зависимостей. Ready показывает только техническую возможность
работы; открытый design, пользовательское решение, CI/hardware/publish
разрешения — отдельные gates. Не запускать задачи по одному лишь ready, ID,
приоритету или тексту PROGRESS. Новые задачи/приоритеты не выводятся из сводки.

## Приёмка, evidence и gates

- Acceptance Criteria конкретной задачи: проверяемые свойства, scope и
  ожидаемые результаты (например CacheLease: pinned не evict, invalidation
  не разрушает активную lease, учёт памяти до освобождения payload).
- Definition of Done — общие требования проекта, определены один раз. Включает
  применимые обязательные тесты, документацию, требуемые метрики, evidence,
  сохранение/публикацию по правилам проекта; не дублировать весь DoD в TODO.
- До реализации проверить согласованность требований, принятых ADR,
  спецификаций, межмодульных контрактов, задачи, AC и плана. Draft предложения
  отделены от действующих норм. После принятия решения обновить канонические
  постоянные документы; TODO содержит ссылки/историю, не единственную норму.
- Exact revision: source commit/dirty patch identity, artifact digest/build ID,
  конкретный run/checkpoint, профиль/окружение/дата, проверенный scope,
  PASS/FAIL/PARTIAL/NOT_RUN/INCONCLUSIVE. Implementation, validation,
  docs-only, acceptance и release revisions могут отличаться. Старый PASS не
  доказывает текущий, upload не равен publication, CI request не равен CI PASS.
- Хранить отрицательные результаты, непроверенные gates, ограничения и findings;
  большие логи/датасеты — адресное evidence с устойчивым locator и digest
  где применимо. Проверка наличия ссылки не доказывает содержание отчёта.
- Architecture Reuse Gate D1–D10 сохраняется. Новый Task Deduplication Gate:
  перед созданием TODO искать по inventory (включая архив), связанным задачам,
  aliases/симптомам, компонентам, findings/evidence и исходникам; определить,
  является ли работа текущим scope, расширением или отдельной задачей.
  Не создавать дубликаты и не сливать несовместимые scope ради формального reuse.
- Цикл работы: согласованный TODO → scope/AC → architecture + task discovery →
  план/анализ → разрешённая реализация → обязательные проверки → evidence →
  актуализация контракта и metadata → regenerate inventory/check → checkpoint/
  публикация → CLOSED лишь при всех обязательных gates. В конкретном проекте
  порядок checkpoint/acceptance определяется его workflow; не выдавать план
  за разрешение, не ослаблять проверку при FAIL.

## CLI и автоматические проверки (проект, не реализация)

Сохраняем `tools/check_docs.py` для архитектуры. Один дополнительный
`tools/tasks.py` (Python standard library, без БД/сервера) вместо множества
скриптов; данные читаются без CLI. Предложенный интерфейс:

```sh
python3 tools/tasks.py check
python3 tools/tasks.py index
python3 tools/tasks.py ready
python3 tools/tasks.py blocked
python3 tools/tasks.py show TODO_012
python3 tools/tasks.py search "cache"
python3 tools/tasks.py graph
python3 tools/tasks.py new "Task name"
```

`check` read-only: уникальность ID (active/archive/reserved), имена/metadata,
ссылки, допустимые состояния, зависимости/циклы, roadmap/ADR references,
наличие evidence и согласованность CLOSED с обязательными gates, stale
inventory, active work references. `index` детерминированно генерирует только
производную секцию, сохраняет ручную координацию. `new` не разрешает реализацию,
проверяет dedup/выдачу ID, создаёт запись только по разрешённому действию.
Объём автоматизации семантических checks, точный формат gates/DoD и CLI output,
конфликтные записи, атомарность записи/политика overwrite и generated section
уточнить до реализации. Отдельно согласовать подключение к обязательному CI.

## Продолжение разработки универсального шаблона

1. Открыть README, этот документ, D1–D10 (starter documentation/workflow),
   MIGRATION, VALIDATION, REFERENCES и текущие starter/tools/templates/tests.
2. Согласовать оставшиеся детали metadata, независимых статусов, dependency
   semantics, ручной next-order, ID allocation/reservations и acceptance.
3. Реализовать D11–D27 в переносимом starter: TODO policy, template, inventory,
   ADR/requirements links, DoD, task details/evidence, обновить AGENTS, ROADMAP,
   PROGRESS, документационные индексы и workflow; убрать дублирующие планы/логи
   только после определения их назначения. Обновить migration/validation guides.
4. Реализовать tasks.py и тесты: valid/invalid metadata, duplicate/reserved ID,
   missing deps/cycles, fail/nonterminal/closed prerequisites, blockers,
   deferred/terminal/replacement, archive, stale index, сохранение ручной секции,
   детерминированный index, отсутствие потери записей, безопасное new и поиск.
   Проверить реальные правила проекта, без фиктивных PASS. Read-only checker,
   CLI tests, локальные ссылки и переходы по навигации. Не вводить mandatory CI.
5. Проверить переносимость шаблона в чистом starter, commit/publish по workflow
   хост-проекта. Только затем начать миграцию IQScope, не теряя ни одного ранее
   утверждённого решения, TODO/ADR ID, unique evidence или ограничения.
6. В пилоте сравнить объём контекста и навигацию на нескольких задачах,
   проверить Task Deduplication и Architecture Reuse, точность статусов и
   восстанавливаемость работы без чата. Доработать шаблон по результатам;
   эффективность пока не подтверждена. Перенос в отдельный репозиторий и
   адаптация Chatter — отдельные действия владельца.

Все несвязанные продуктовые работы приостановлены до завершения шаблона и
его проверки. Специфический порядок IQScope сохраняется в ROADMAP/PROGRESS
хост-проекта, не в универсальной политике.

[chatter-policy]: https://github.com/dreamworkerln/lora-sack-protocol/blob/dev_chat_binary/chatter/TODO_MANAGEMENT_POLICY.md
[chatter-inventory]: https://github.com/dreamworkerln/lora-sack-protocol/blob/dev_chat_binary/chatter/TODO_INVENTORY.md
[chatter-progress]: https://github.com/dreamworkerln/lora-sack-protocol/blob/dev_chat_binary/chatter/PROGRESS.md
[chatter-todos]: https://github.com/dreamworkerln/lora-sack-protocol/tree/dev_chat_binary/chatter/todos
[chatter-038]: https://github.com/dreamworkerln/lora-sack-protocol/blob/dev_chat_binary/chatter/todos/TODO_038_BLE_STACK_AUDIT_AND_INGRESS_SAFETY.md
[chatter-045]: https://github.com/dreamworkerln/lora-sack-protocol/blob/dev_chat_binary/chatter/todos/TODO_045_ARCHITECTURE_CAPABILITY_MAP_AND_REUSE_GATE.md
[chatter-046]: https://github.com/dreamworkerln/lora-sack-protocol/blob/dev_chat_binary/chatter/todos/TODO_046_COMPRESS_REPEATED_FAULT_LOGS.md
[chatter-047]: https://github.com/dreamworkerln/lora-sack-protocol/blob/dev_chat_binary/chatter/todos/TODO_047_SELECTIVE_ACK.md
