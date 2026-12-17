# Tooling — руководство по CLI

Справочник по инструментам для агента и человека (P5 и расширение P7).
Нормативные форматы и полномочия определены в [DOCUMENTATION](DOCUMENTATION.md),
[TODO policy](TODO_MANAGEMENT_POLICY.md), [Review policy](REVIEW_MANAGEMENT_POLICY.md),
[EVIDENCE_POLICY](EVIDENCE_POLICY.md) и [WORKFLOW](WORKFLOW.md).
Сценарии применения — [PLAYBOOK](PLAYBOOK.md). Этот документ не второй источник
metadata schemas и не разрешение на выполнение любой команды.

## Запуск

Python 3.9+ (целевой минимум), только standard library; pip, server, база данных,
GitHub API и обязательная CI не нужны. Скопировать tools/ целиком, не только три
entrypoint. Проверить выбранный interpreter и запускать все команды им.
Операционная проверка P5 выполнена на Linux/Python 3.13.5; поддержка 3.9+
ещё требует отдельных runtime tests, в том числе 3.12 и Windows.
Команды ниже из корня целевого проекта; подставлять фактические ID/пути/значения.
Для оболочки Windows использовать соответствующий executable и quoting.

```sh
python3 --version
python3 tools/docs.py --help
python3 tools/tasks.py --help
python3 tools/reviews.py --help
python3 tools/tasks.py new --help
python3 tools/reviews.py new --help
```

Общий параметр --root PATH задаётся **до** подкоманды. По умолчанию cwd;
поиск родительского Git root не выполняется. Например, из корня репозитория
методологии: python3 starter/tools/docs.py --root starter check.
В целевом проекте запускать tools/docs.py и аналогично остальные.
Старое имя check_docs.py выведено из употребления; не запускать оба checker.

## Быстрый маршрут

```sh
python3 tools/docs.py check
python3 tools/tasks.py check
python3 tools/reviews.py check
```

Все три команды read-only и дополняют друг друга. Сначала установить scope,
проверить фактический checkout, полномочия и применимый workflow. Не менять
файлы просто потому, что checker нашёл ошибку. Не считать exit 0 приёмкой.
Если нужны новые задачи/ревью или изменение inventory — отдельное
разрешённое действие; после изменения снова выполнить проверки.
Обычный check не выполняет код проекта, сборку, тесты, внешние CI/hardware,
сетевые запросы или проверку raw logs. Не добавлять эти команды в CI без
проектного согласования.

## docs.py

| Команда | Действие | Запись |
| --- | --- | --- |
| check | Markdown-пути, поддерживаемые anchors, reachability docs/, ADR ID/status/replacement, формальное покрытие SYSTEM_MAP/L2–L4 | Нет |

Проверяет обязательные entrypoints, опциональные README/inventories и
Markdown под docs/, todos/, reviews/, включая архив. Не требует архитектурной
reachability каждого task/review; проверяет ссылки в них. Проверка ссылок
поддерживает обычные same-line inline links (в том числе code label),
reference links/definitions и ATX headings. Reference labels разрешаются
по определениям всего документа; evidence/search используют строку
фактической ссылки. Docs проверяет также сами определения, но для
достижимости нужен переход по ссылке. Определение занимает всю строку,
включая необязательный title в кавычках или скобках. Для путей с пробелами
или вложенными скобками используйте угловые скобки внутри ссылки. Игнорирует
fenced blocks, literal inline code, images и HTML comments. Это не
полный Markdown renderer: сложные конструкции, raw HTML, внешние URL и
непроверенные heading fragments не гарантированно покрыты; см. DOCUMENTATION.
Source line fragments — проверка существования пути, не проверка номера строки.
Symlink trees/documents не обходятся; local target не должен выходить из root.
P7.1: проверяет активные/retired mechanism IDs, адресуемые L2-разделы,
структуру полей, статусы и typed L3/L4/ADR references. Для обязательных
ссылок не подставляет README вместо файла; недоступный target не считается
отсутствующим. Не обнаруживает гарантированно механизм, отсутствующий во всех
архитектурных записях, и не проверяет семантическое соответствие code/contracts.
P7.2: независимо проверяет обязательный минимум нормативов и WF-01–21,
прямые ссылки AGENTS, достижимость обязательных документов из AGENTS alone,
project normative routes, architecture/development/ADR indexes, таблицу выбора
WF, точные anchors, структуру H3 и ссылки именно в Required reading.
Общий multi-entry граф сохранён для прежней проверки docs reachability, но не
подменяет L0. Managed routes требуют реальных локальных Markdown-файлов
(без symlink/directory fallback). Удаление обязательного норматива вместе с
индексом или ссылками — ERROR. Недоступная обязательная проверка — SKIPPED
с exit 2, если нет ERROR; exit 1 имеет приоритет. Наличие маршрута не доказывает
содержание инструкции или фактическое её выполнение; применить
[WF-21](PLAYBOOK.md#wf-21-architecture-and-documentation-audit).

## tasks.py

| Подкоманда | Действие | Запись |
| --- | --- | --- |
| check | TODO schema, active/archive, states, gates, dependencies, references, own inventory, PROGRESS/next-action | Нет |
| index | Пересчитать generated block TODO_INVENTORY.md | Да |
| ready | Технически READY с design state | Нет |
| blocked | WAITING/BLOCKED/DEFERRED и причины | Нет |
| graph | depends_on и superseded_by edges | Нет |
| show ID | Путь и основной TODO.md | Нет |
| related-adr ADR-ID | Типизированные отношения и origin-only active/archive TODO | Нет |
| search QUERY | Поиск в записях и связанных Markdown внутри их каталогов, включая архив | Нет |
| new TITLE --description TEXT | Создать DRAFT/OPEN/NOT_RUN | Да |
| evidence ID [--hash] | Выбранная цепочка evidence: availability / integrity | Нет |

Примеры чтения (ID должен существовать):

```sh
python3 tools/tasks.py ready
python3 tools/tasks.py blocked
python3 tools/tasks.py graph
python3 tools/tasks.py search "cache"
python3 tools/tasks.py show TODO_042
python3 tools/tasks.py related-adr ADR-001
```

`related-adr` проверяет канонический ADR ID и наличие решения, выводит статус,
TODO ID, execution, relation, scope, active/archive и путь; отсутствие связей
известного ADR — INFO/0, неизвестный ADR — ERROR/1, недоступная обязательная
проверка — SKIPPED/2. Не переписывает ссылки и не является impact analysis.
`check` проверяет architecture_coverage и его применимые механизмы, локальную
assessment и связанные ADR; CLOSED без допустимого PASS — ERROR, исторический
legacy — WARNING, подлинность baseline проверяется отдельно. Отдельный
`docs.py check` нужен для полного покрытия документации; exit 0 не приёмка.

search — case-insensitive substring, вспомогательный поиск, не semantic
dedup и не обход всего дерева исходников, чужих задач или внешних журналов.
READY не разрешает работу. DRAFT может быть технически READY для
согласования дизайна; реализация требует принятых scope/AC и разрешения.

Пример **только для согласованного создания** (описание иллюстративно):

```sh
python3 tools/tasks.py new "Cache timeout" --description "Investigate the actual timeout failure" --slug CACHE_TIMEOUT
python3 tools/tasks.py index
python3 tools/tasks.py check
```

new выделяет ID, создаёт основной файл, печатает фактический ID/path;
проверяет структуру явно добавленного compact evidence до записи;
не обновляет inventory автоматически. --slug нужен, если ASCII slug
нельзя вывести из title (например, название целиком кириллицей).
--reservation-owner OWNER — только заранее согласованный диапазон ID;
не имитирует lock. При ручном редактировании TODO следовать TODO policy.
Нет команд start/close/approve/archive/reopen: изменять запись вручную
с соблюдением workflow. index требует существующего корректного TODO
inventory skeleton, не создаёт его из ничего.

## reviews.py

| Подкоманда | Действие | Запись |
| --- | --- | --- |
| check | REVIEW schema/status/verdict, findings, history, triage, references, own inventory | Нет |
| index | Пересчитать generated block или явно активировать REVIEW_INVENTORY.md | Да |
| pending | IN_PROGRESS/BLOCKED и причины | Нет |
| triage | Список PENDING/DEFERRED/DISPUTED findings | Нет |
| history ID | Связанный граф previous_reviews (ветвления/слияния) | Нет |
| show ID | Путь и основной REVIEW.md | Нет |
| search QUERY | Поиск в записях и связанных Markdown внутри их каталогов, включая архив | Нет |
| new TITLE ... | Создать IN_PROGRESS/NOT_ISSUED | Да |
| evidence ID [--hash] | Выбранная цепочка evidence: availability / integrity | Нет |

```sh
python3 tools/reviews.py pending
python3 tools/reviews.py triage
python3 tools/reviews.py search "timeout"
python3 tools/reviews.py show REVIEW_014
python3 tools/reviews.py history REVIEW_014
```

triage только перечисляет findings, не создаёт TODO, не выставляет
disposition. history не превращает ветвящийся граф в линейную историю.
При отсутствии records и inventory обычный check сообщает INFO: не
активировано. Реальные ссылки на отсутствующие records — ошибка.
После первого нового отчёта выполнить reviews.py index; явный index может
создать и пустой реестр, но без необходимости не активировать подсистему.
При первой активации добавить действительную ссылку на REVIEW_INVENTORY.md
из достижимого от AGENTS индекса (например docs/README.md) согласно Review
policy. index не редактирует документационный граф; затем применить все три
check по разрешению. Не создавать ссылку на ещё не существующий inventory.

Для разрешённого нового прохода сначала установить фактический target.
Пример POSIX shell **только если проверяется чистый текущий HEAD**;
убедиться в чистоте checkout, заменить имя репозитория/автора/scope/contracts
на действительные значения. Если detached HEAD, --branch опустить.

```sh
TARGET=$(git rev-parse HEAD)
python3 tools/reviews.py new "Cache audit" --type IMPLEMENTATION_ENGINEERING_AUDIT --reviewer "actual-reviewer" --mode INDEPENDENT --repository "actual-project" --commit "$TARGET" --checkout CLEAN --scope "Cache subsystem" --contracts "Actual accepted cache contracts" --slug CACHE_AUDIT
python3 tools/reviews.py index
python3 tools/reviews.py check
```

Required: title, --type, --reviewer, --mode, --repository, --commit (full
lowercase SHA), --checkout CLEAN/DIRTY, --scope. Дополнительно --contracts,
--branch, --snapshot-evidence, --slug, --reservation-owner.
Значения type/mode перечислены в --help и Review policy.
Для DIRTY требуется --snapshot-evidence — уже доступный compact Markdown
record с восстанавливаемым snapshot, путь **от будущего REVIEW.md**.
Например, ../../snapshot.md при записи в reviews/REVIEW_NNN_NAME/ и
существующем snapshot.md в корне. Не подставлять HEAD вместо фактически
переданного или проверенного target. --contracts можно опустить только
для создания заготовки, заполнить перед проверкой. IAR начинается с
NOT_CHECKED, не заявленной выполненной coverage. CLI new не является
импортёром исторического отчёта с неизвестными полями; нормализовать
такой отчёт по Review policy вручную. Не применять new для повторного
импорта того же pass. Не выдавать self-review за независимое.

Для отдельного WF-21 при разрешённом создании использовать `reviews.py new`
с `--type ARCHITECTURE_REVIEW --audit-scope DELTA|SUBSYSTEM|FULL` (выбрать
одно значение), остальными обязательными аргументами выше и фактическими
scope/contracts. Комбинация с другим type недопустима. CLI создаёт
`audit_profile: ARCHITECTURE_COVERAGE` и восемь строк Audit Coverage
NOT_CHECKED; это заготовка, не проведённая ревизия. Без `--audit-scope`
старые типы и обычный ARCHITECTURE_REVIEW сохраняют прежнее поведение.
`reviews.py check` проверяет парность полей, обязательные направления,
совместимость статусов покрытия с GREEN/FULL, наличие Mechanism inventory
у COMPLETE профиля (`ACOV-REVIEW-PROFILE`). Не оценивает фактическую
полноту исходного поиска или корректность verdict. См.
[Review policy](REVIEW_MANAGEMENT_POLICY.md#architecture-coverage-profile-wf-21).

## Evidence и локальное хранилище

Правила и schema — [EVIDENCE_POLICY](EVIDENCE_POLICY.md).
На конкретной машине создать evidence.local.json в корне (ignored).
Пример с условными абсолютными путями, не требование создавать каталоги:

```json
{
  "storages": {
    "experiment_journal": "/home/user/journal_of_experiments",
    "review_journal": "/home/user/journal_of_reviews"
  }
}
```

Имена storage IDs должны совпадать с locator. Относительные paths внутри
locator/manifest — portable POSIX, без traversal, пустых компонентов,
symlinks/reparse points, drive/UNC substitution. Machine-local mapping
использует реальные native absolute paths. Не коммитить mapping, пароли,
полные журналы или пакеты. Для уже выполненного run сохранить compact
result и recipe, в результате указать ## Evidence Locators с реальным
storage/run_id/manifest, опционально selected artifacts.
При наличии locator с omitted artifacts проверяются все объявленные в
manifest artifacts, поэтому для больших журналов явно выбрать нужные.

```sh
python3 tools/tasks.py evidence TODO_042
python3 tools/tasks.py evidence TODO_042 --hash
python3 tools/reviews.py evidence REVIEW_014
python3 tools/reviews.py evidence REVIEW_014 --hash
```

| Уровень | Что действительно проверяется |
| --- | --- |
| Обычный check | Структура locator и compact links; без external mapping/manifest/raw reads |
| evidence ID | Выбранные manifests и возможность открыть объявленные regular files; без чтения их содержимого |
| evidence ID --hash | Размер и объявленный SHA-256, streaming 1 MiB, без загрузки целого файла |

Discovery следует явным gate/snapshot/addenda/reassessment/Evidence/Validation
и finding Evidence links, с visited set. Typed finding включает shared
record locators, compact links из верхнеуровневого ## Evidence (общая
опора всех findings) и Evidence выбранного finding, не Validation,
соседние findings/history. При возврате через связанные compact records
к исходному REVIEW остаётся выбранный finding. Отдельная ссылка на весь
REVIEW вне этой области расширяет выборку. Частную опору помещать в
Evidence самого finding.
Глобальная структурная ошибка может остановить даже scoped evidence command.
Если raw journal недоступен, обычный check не ломается из-за этого;
явная availability/hash не подтверждается. При отсутствии digest
--hash возвращает SKIPPED, а без объявленных артефактов INFO (exit 0,
нет применимой проверки, не PASS). Доступность не означает корректность
данных, а совпадение hash не доказывает правильность эксперимента.
Проверка обнаруживает изменения отдельных файлов, но не обеспечивает
атомарный snapshot всего журнала или защиту от враждебной конкурентной
замены дерева. Не менять внешнее хранилище во время проверки.

## Диагностика и коды возврата

| Level | Интерпретация |
| --- | --- |
| ERROR | Нарушение формального контракта; остановить операцию и выяснить причину |
| WARNING | Значимое ограничение/историческое несоответствие; оценить, не игнорировать автоматически |
| INFO | Информация, в том числе неактивированная подсистема или отсутствие артефактов |
| SKIPPED | Проверка не проведена; читать причину, обязательность и exit code; не равна N/A |

| Exit | Интерпретация |
| --- | --- |
| 0 | Нет формальной ошибки в проверенном scope; предупреждения/обычные skips возможны |
| 1 | Обнаружена integrity error; имеет приоритет над незавершённой проверкой |
| 2 | Usage/config/unavailable explicit check или операция не завершилась; возможны частичные изменения |

При нескольких командах фиксировать результат каждой, а не только exit
последней. Для read-only запросов ошибки в общих records могут остановить
команду до вывода результатов. Для диагностики откройте исходный файл
по пути из сообщения или найдите нужный ID в активных записях и архиве.
После исправления в пределах полномочий повторите запрос.
Не придумывать результат по отсутствию вывода.

## Изменение файлов и устранение ошибок

- new — только создание записи; index — только generated inventory
  (явная активация REVIEW допустима). Остальные команды read-only.
  Никаких автоматических commits, push, state transitions или выполнения
  команд из отчётов. После new запомнить фактический ID, проверить запись,
  регенерировать нужный index.
- Stale inventory: сверить канонические records и ручную часть; если
  изменения разрешены, index соответствующего домена, затем check.
  Не править generated строки вручную. При malformed markers восстановить
  их по корректному skeleton/истории после согласования; не затирать ручной текст.
- Invalid metadata/duplicate ID/cycle/missing link: найти конкретный
  источник и конфликт. Не менять ID задним числом, не ослаблять проверку,
  не удалять историю, не придумывать dependencies. При конфликте веток
  согласовать разрешение с владельцами, повторить все проверки.
- Missing reciprocal finding: проверить обе стороны origin_findings и
  Finding Triage. Не создавать фиктивную TODO и не помечать finding FIXED.
- Unavailable external storage: проверить machine-local mapping/доступ;
  не переписывать PASS/verdict и не создавать фальшивый manifest.
  Missing configured artifact, malformed manifest, wrong size/hash —
  integrity errors, расследовать. Разрешённый новый run получает новый ID.
- Concurrent change/partial creation: остановиться, проверить дерево и
  фактические файлы, сообщить о частичной записи; не повторять new вслепую.
  Existing index uses optimistic source rechecks + same-directory atomic
  replacement; new review index uses exclusive hard link. При неподдерживаемой
  filesystem operation не использовать небезопасную замену. Это не
  распределённый lock, CAS или межфайловая транзакция.
- После разрешённых исправлений: синхронизировать соответствующие indexes
  и PROGRESS, выполнить три check, необходимые engineering tests/evidence,
  проверить diff и действительные полномочия на публикацию.

## Внутренняя архитектура инструментов

Для разработчика инструментария, не обязательный контекст обычного агента:

| Модуль | Ответственность |
| --- | --- |
| docs.py | Documentation CLI и проверка paths/anchors/reachability/architecture |
| tasks.py | TODO CLI |
| reviews.py | REVIEW CLI |
| common.py | Diagnostics, strict JSON, path/snapshot и safe writes |
| markdown_support.py | Markdown subset, sections, headings, links |
| record_support.py | Record identity/discovery/reservations и exclusive creation |
| record_validation.py | Shared schema primitives, graphs, search и inventory cell escaping |
| task_model.py | Общий project snapshot, TODO validation/scheduling/inventory |
| architecture_support.py | Общая grammar L1–L4, ADR identity, normative routing |
| task_architecture.py | TODO architecture coverage, scoped assessment и ADR resolver через snapshot |
| review_model.py | REVIEW schema/history/triage/inventory, shared reciprocal checks |
| evidence_support.py | Shared evidence discovery, structure, availability/hash |

Не копировать parser/validation в новые CLI. Полные схемы см. policies.
Проверки самой методологии и история тестов находятся в VALIDATION.md
репозитория методологии (не обязательный файл целевого проекта).
