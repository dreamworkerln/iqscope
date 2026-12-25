# IQScope — согласованность документации и реализации Viewer

## Metadata

```json
{
  "id": "REVIEW_001",
  "title": "IQScope — согласованность документации и реализации Viewer",
  "type": "ARCHITECTURE_REVIEW",
  "status": "COMPLETE",
  "verdict": "RED",
  "reviewer": "Codex",
  "review_mode": "SELF_REVIEW",
  "created": "2026-12-25",
  "updated": "2026-12-25",
  "target": {
    "repository": "IQScope",
    "commit": "9b48cf509ddd1d36986b09a9b4ab6044b1fd9ee7",
    "checkout": "CLEAN",
    "branch": "dev_exp_merge_pentabasis"
  },
  "audit_profile": "ARCHITECTURE_COVERAGE",
  "audit_scope": "FULL"
}
```

## Scope

FULL: документация проекта, реестры, навигация и соответствие механизмов исходникам, тестам и evidence. Статическое исследование, без CI и аппаратного запуска.

## Governing Contracts

WF-21, DOCUMENTATION, REVIEWER, REVIEW_MANAGEMENT_POLICY, EVIDENCE_POLICY, SYSTEM_MAP, REQUIREMENTS, ADR-048, CACHE_SCHEDULER, SELF_BENCHMARK


## Audit Coverage

| Direction | Method / scope | Status | Evidence / limitations |
| --- | --- | --- | --- |
| DOC_TO_CODE | Реестр механизмов, требования Viewer, сборка, запуск и диагностика | PARTIAL | F001–F005. Сверены выбранные пути, без воспроизведения всех контрактов. |
| CODE_TO_DOC | Состав целей, входы приложения, источники и зависимости | PARTIAL | Перечень ниже. Не проверена каждая ветка обработки отказов. |
| L1_L4 | SYSTEM_MAP → карточки → контракты → код и тесты | PARTIAL | Роли и маршруты проверены инструментами, пробелы тестов F006. |
| CONTRACT_SEMANTICS | Статусы возможностей и замеры | PARTIAL | SystemInfo, Performance Monitor, STFT, Viewer. Не все алгоритмы DSP. |
| STATUS_EVIDENCE | Инвентарь и текущая передача | PARTIAL | 25 задач проверены структурно. TODO_001, 007, 009, 020, 025 рассмотрены адресно. Сырые логи не перепроверялись. |
| NORMATIVE_ROUTES | AGENTS → PROGRESS, PLAYBOOK, TOOLING, индексы и передача | PARTIAL | WF-10/21, маршрут сборки F001, F005. Другие сценарии проверены структурно. |
| ADR_TODO | Индекс ADR и связи тематических карточек | PARTIAL | Проверены ссылки и прямые зависимости, включая ADR-048. Нет построчной проверки всех решений. |
| CHECKS | Три read-only проверки, Git и статический поиск | COMPLETE | См. Validation. Прежние отчёты не зачтены за повторное выполнение. |

## Mechanism inventory

**Со стороны документации.** В [карте](../../docs/architecture/SYSTEM_MAP.md) 22 записи. Входные данные, синтез, метаданные и поток, координаты и спектр, вычислительные ресурсы, планирование и кэширование, GUI и завершение, диагностика и сборка, планируемые запись и анализ.

**Со стороны реализации.** По git ls-files для src и include, целям CMake, вызовам main и владельцам состояния получены следующие цепочки. Идентификаторы справа добавлены при сопоставлении.

| Наблюдаемый путь | Владелец или ресурс | Сопоставление с L1 |
| --- | --- | --- |
| Raw IQ, имя GQRX, обработка XML Anritsu, чтение блоков, генератор, публикация Replay | core/io и выбор источника окном | iq-io, iq-synthesizer, sdr-live, viewer-presentation |
| Sidecar, codec, доступ к файлу и хранилище метаданных | модель core и Qt application | sidecar. Не подтверждает полноценную запись эфира (recording). |
| Преобразования времени и частоты, FFT, STFT, спектр, окна, сетки | core/coordinates и core/fft | coordinates, spectral, fft-context-pool. Выделение интерфейса не подтверждает полный roi-workflow или post-mvp-analysis. |
| Резервы RAM, leases, очередь работников, подписки на тайлы, отмена, предвыборка и LOD | ResourceBudget, кэш, TaskScheduler, STFT pipeline | resource-budget, typed-cache, task-scheduler, inflight-registry, stft-prefetch-lod |
| Окно, приборы, общий viewport, камера OpenGL, управление колесом, сценарий демонстрации, остановка | main, Spectrogram, Waveform, Full Span, таймеры Qt | viewer-presentation, application-shutdown. Ввод 3D и демонстрация требуют маршрута F004. |
| Версия, очередь сообщений, мост Qt, сведения о системе, панель метрик, запуск сценариев и отчёт | ядро и Qt application | build-info, logging, system-info, performance-monitor, self-benchmark |

Сопоставление по обязанностям. В обследованных путях не доказана необходимость нового независимого владельца. Общие элементы управления и демонстрация могут быть описаны внутри Viewer. Частичные и запланированные карточки не означают наличие готового оборудования, записи или DSP.

## Findings

### F001 — Передача смешивает две ветки

```json
{"id": "F001", "severity": "HIGH", "confidence": "VERIFIED", "type": "DEFECT", "origin": "UNKNOWN", "acceptance_blocking": true}
```

**Location:** HANDOFF.md:5–7, 30–47, PROGRESS.md:12–18.

**Governing Contract:** WF-19, WF-21 и docs/BUILD.md:48–76.

**Failure Scenario:** После переключения на dev_exp_merge инструкция требует build/profile. На локальной ветке передачи соответствующего пресета нет. PROGRESS повторяет оборванную строку о владельце.

**Impact:** При продолжении на другом хосте можно потерять из виду локальные изменения и проверить другую конфигурацию. Блокирует воспроизводимость инструкции.

**Evidence:** git show dev_exp_merge:CMakePresets.json не содержит profile. В HEAD он есть. git log -1 -- HANDOFF.md указывает на изменение профилирования, после которого были ещё два коммита.

**Acceptance Criteria:** Развести историческую проверку и текущий checkout, указать ref с доступным preset, проверить последовательность от чистого каталога. Полномочия на публикацию не переносить.

### F002 — Ручная очередь расходится с карточкой TODO_020

```json
{"id": "F002", "severity": "MEDIUM", "confidence": "VERIFIED", "type": "CONTRACT_INCONSISTENCY", "origin": "UNKNOWN", "acceptance_blocking": true}
```

**Location:** TODO_INVENTORY.md:24–26,52 и PROGRESS.md:97–101.

**Governing Contract:** TODO policy, статусы реализации и проверки независимы.

**Failure Scenario:** В начале реестра перенос Waveform ждёт обсуждения. В карточке и таблице задача принята и реализована с FAIL. I/Q назван третьей вкладкой.

**Impact:** При выборе следующего действия можно повторить уже реализованную работу и пропустить открытый результат проверки.

**Evidence:** todos/TODO_020_WAVEFORM_SHARED_CACHE/TODO.md:7–16, src/app/main.cpp:148–157.

**Acceptance Criteria:** Ручной текст согласован с карточкой, FAIL сохранён до новой проверки. Порядок вкладок совпадает с main. Генерируемые строки оставлены инструменту.

### F003 — SystemInfo уже включён в Quick Benchmark

```json
{"id": "F003", "severity": "MEDIUM", "confidence": "VERIFIED", "type": "DEFECT", "origin": "UNKNOWN", "acceptance_blocking": false}
```

**Location:** docs/architecture/systems/PLANNED.md:34–38.

**Governing Contract:** L2 system-info и контракт SELF_BENCHMARK.

**Failure Scenario:** Карточка относит сбор сведений при Benchmark к будущим инкрементам.

**Impact:** Читатель ошибётся в составе отчёта и может запланировать повторную интеграцию.

**Evidence:** src/app/BenchmarkRunner.cpp:153 вызывает readSystemInfo. src/app/BenchmarkReport.cpp:74–85,362 сериализует system_info.

**Acceptance Criteria:** Отделить доступные поля от ещё отсутствующих и сверить JSON по ключам. Не приписывать проверку GPU.

### F004 — Описание Viewer не различает базовый набор и эксперимент

```json
{"id": "F004", "severity": "MEDIUM", "confidence": "VERIFIED", "type": "TECHNICAL_DEBT", "origin": "UNKNOWN", "acceptance_blocking": false}
```

**Location:** docs/architecture/systems/PLANNED.md:276,311,436,518 и docs/REQUIREMENTS.md:29.

**Governing Contract:** DOCUMENTATION, L1–L4. Базовая версия 0.1 в TODO_007 остаётся историческим срезом.

**Failure Scenario:** Текущая карточка перечисляет четыре вкладки и три обновления Replay. В коде пять вкладок, четыре получателя refreshLive и общая основа у 2D и 3D.

**Impact:** Можно пропустить Time Overview при проверке Replay и перепутать номера вкладок.

**Evidence:** src/app/main.cpp:148–157,180–182,512–521. Вход --technodrama описан в TODO_023, а поиск по docs/architecture не ведёт к нему или ViewerX11Wheel.

**Acceptance Criteria:** Указать раскладку эксперимента, четыре получателя и владельца общей поверхности. Дать маршрут к вводу X11 и демонстрации, сохранив границы прототипа.

### F005 — Сборочная инструкция и карточка монитора описывают старую проверку

```json
{"id": "F005", "severity": "MEDIUM", "confidence": "VERIFIED", "type": "CONTRACT_INCONSISTENCY", "origin": "UNKNOWN", "acceptance_blocking": false}
```

**Location:** docs/BUILD.md:90–94 и docs/architecture/systems/PERFORMANCE_MONITOR.md:31–38.

**Governing Contract:** Режимы сборки Viewer, ADR-048 и CACHE_SCHEDULER.

**Failure Scenario:** Описание ограничивает тест минимальным окном. Карточка обещает время первого тайла без оговорки о конфигурации.

**Impact:** В Release ожидают недоступные измерения и неверно оценивают объём smoke.

**Evidence:** src/app/main.cpp:1171–1318 проверяет навигацию, смену FFT, точный тайл и About. PerformanceMonitorDock.cpp:264–272,319–329 различает источник и профиль. BenchmarkCore.cpp:510–522 использует свои замеры.

**Acceptance Criteria:** Описать фактические проверки, границу offscreen и доступность времён отдельно для Spectrogram и Quick Benchmark. Не заявлять проверку аппаратного OpenGL.

### F006 — Для трёх карточек отсутствует проверяемый маршрут к тестам

```json
{"id": "F006", "severity": "LOW", "confidence": "VERIFIED", "type": "VALIDATION_GAP", "origin": "UNKNOWN", "acceptance_blocking": false}
```

**Location:** docs/architecture/systems/PLANNED.md:40–48,89–101 и IQ_SYNTHESIZER.md:31–39 в том же каталоге.

**Governing Contract:** WF-21, DOCUMENTATION, EVIDENCE_POLICY.

**Failure Scenario:** При переходе из карты в system-info, self-benchmark и iq-synthesizer отсутствуют объявленные профильные тесты.

**Impact:** Нельзя определить покрытие реализации по карточке.

**Evidence:** Три уникальных предупреждения ACOV. TODO_009 имеет NOT_RUN. Наличие запуска GUI не доказывает точность синтезатора.

**Acceptance Criteria:** Для каждого компонента связать существующий подходящий тест и evidence либо явно сохранить пробел до адресной проверки. Не выставлять PASS по косвенным данным.

## Validation

На исходном чистом снимке из корня выполнены python3 -B tools/docs.py check,
python3 -B tools/tasks.py check и python3 -B tools/reviews.py check. Все вернули 0.
144 Markdown в области docs checker, 0 ошибок, 4 предупреждения, 0 пропусков.
Три пробела тестов и рекомендация пересмотреть размер AGENTS.md (>10 КиБ).
25 TODO, предупреждение о legacy baseline TODO_001. До этой записи 0 REVIEW.
Проверены статусы с учётом ранее закрытых задач, пути source/tests, порядок
вкладок, запись системных полей, профиль CMake и ветка из HANDOFF через git show.
Точечная сверка API уведомления планировщика и вызовов приложения подтверждает
наличие соответствующих входов. Методы воспроизведения — git show по SHA
из Metadata и указанным путям, команды check из TOOLING. Локальная ветка
передачи проверялась без сетевого обновления.

## Assessment

RED для согласованности документации. F001 и F002 блокируют использование
передачи и очереди как однозначной инструкции к продолжению работ.
Правильная структура ссылок не устраняет эти конфликты. Вердикт относится
к исходному снимку. Повторная оценка требует проверки исправленных маршрутов
и статусов на новом снимке.

## Limitations

SELF_REVIEW, первичная ретроспективная оценка снимка без базы для вывода
о регрессиях. FULL задаёт область поиска, фактическая глубина частичная.
Не выполнены сплошная семантическая проверка каждого ADR и доказательства,
новый CI, тесты приложения, ручной X11, проверка SDR и внешних журналов.
Приведённые номера строк относятся к target. Подтверждение целостности
всей реализации и независимая приёмка отсутствуют.
