# Базовый GUI IQScope

## Metadata

```json
{
  "id": "TODO_003",
  "title": "Базовый GUI IQScope",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "PASS",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "performance-monitor", "action": "NEW"},
      {"id": "resource-budget", "action": "REUSE"},
      {"id": "build-info", "action": "REUSE"}
    ],
    "result": "PASS",
    "assessment": "#architecture-coverage"
  },
  "validation_gates": [
    {
      "id": "GUI_RELEASE_SMOKE",
      "required": true,
      "result": "PASS",
      "evidence": "#проверка-базовой-панели"
    }
  ],
  "related_adrs": [
    {
      "id": "ADR-048",
      "relation": "AFFECTED_BY",
      "scope": "Встроенная панель Performance Monitor и неблокирующее обновление показателей."
    }
  ]
}
```

## Description

Подготовить базовый Qt-интерфейс IQScope: главное окно, меню и место для отображения текущей производительности.


## Scope

- Переиспользовать существующее главное окно Qt и меню Help → About IQScope.
- При запуске открывать главное окно развёрнутым, сохраняя системный заголовок
  и кнопки управления окном.
- Первый этап GUI — View → Performance Monitor. Для центра окна достаточно
  существующего каркаса. Приборы анализа сигнала относятся к будущим этапам.
- Правая панель с вкладками по группам метрик, скрытая при запуске.
  Панель можно отстыковать и включить «Поверх окон».
  [Описание панели](../../docs/architecture/systems/PERFORMANCE_MONITOR.md#поведение-панели).
- Сбор новых метрик, SystemInfo, компоновка приборов Viewer и реализация
  Self Benchmark оформляются отдельно. Help → Benchmark предусмотрен
  [контрактом 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md)
  как отдельное действие для запуска измерений и просмотра результатов.

## Согласованные метрики

Указатель по подсистемам. Точные перечни, формулы и условия доступности
заданы в связанных разделах.

| Подсистема | Что измеряем | Согласованный раздел |
| --- | --- | --- |
| Отрисовка и обработка IQ | FPS, время кадра, FFT/s, пропускная способность IQ | [ADR-048](../../docs/adr/ADR-048-performance.md) |
| Память процесса и учёт ресурсов | RSS/peak, anonymous/file RSS, PSS, swap, виртуальный размер и mapped IQ. Managed RAM, GPU Cache, рабочие буферы, резервы, pinned и retired | [Метрики памяти](../../docs/architecture/contracts/CACHE_SCHEDULER.md#утверждённые-диагностические-метрики-дополнение-adr-048) |
| ResourceBudget | Пиковый расход, доступный бюджет, допуски и отказы, ожидание памяти, превышение лимита и изменения бюджета | [Дополнительная диагностика, вопрос 4](../../docs/architecture/contracts/ROI_WORKFLOW.md#дополнительная-диагностика-вопросов-15-утверждено) |
| Кэш и тайлы | Попадания, инвалидация, замены хвостовых тайлов, геометрия тайлов, lease, вытеснение и фактическое освобождение ресурсов | [Дополнительная диагностика, вопросы 2, 3 и 5](../../docs/architecture/contracts/ROI_WORKFLOW.md#дополнительная-диагностика-вопросов-15-утверждено) |
| Worker pool и FFT-контексты | Занятость воркеров, очередь и ожидание памяти, активные FFT-контексты, переиспользование, FFTW plans и рабочая память | [Worker Statistics, §6.8](../../docs/architecture/contracts/CACHE_SCHEDULER.md#worker-statistics-утверждён-пункт-68) |
| Планировщик | Очереди по приоритетам, причины ожидания, длительность ожидания и выполнения, исходы задач | [Scheduler Statistics, §7.9](../../docs/architecture/contracts/CACHE_SCHEDULER.md#scheduler-statistics-утверждён-пункт-79) |
| Запросы и дедупликация | Запросы и физические jobs, cache hit rate, объединение запросов, подписки, stale results и задержка отмены | [Request & Deduplication Statistics, §8.12](../../docs/architecture/contracts/CACHE_SCHEDULER.md#request-deduplication-statistics-утверждён-пункт-812) |
| Prefetch и LOD | Полезные и невостребованные prefetch-тайлы, отмены, паузы, расход по уровням LOD, покрытие preview и задержки preview/exact | [Prefetch & LOD Statistics, §9.13](../../docs/architecture/contracts/CACHE_SCHEDULER.md#prefetch-lod-statistics-утверждён-пункт-913) |
| IQ-источники и ROI | Открытые источники, активные views и читатели, доступность источников, нарушения границ, несовпадения ревизий, объём чтения через ROI | [Source & ROI Statistics, §2.12](../../docs/architecture/contracts/ROI_CONTRACTS.md#roi-2-iqsourceview) |
| Экспорт | Скорость и объём экспорта, RAM, статусы задач, ошибки I/O и метаданных, длительность блока, отмены и завершения | [Export Statistics, §3.14](../../docs/architecture/contracts/ROI_CONTRACTS.md#roi-3-материализация-и-provenance-mvp) |
| DSP-преобразования, вторая очередь | Пропускная способность, входные и выходные отсчёты, рабочая память, исходы, ошибки и задержки блоков | [DSP Processing Statistics, §4.12](../../docs/architecture/contracts/ROI_CONTRACTS.md#roi-4-dsp-преобразования-вторая-очередь) |
| Жизненный цикл и завершение | Фазы shutdown, задержки отмены, оставшиеся jobs, источники, FFT-контексты, lease, ресурсы и ошибки освобождения | [Shutdown & Lifecycle Statistics, §10.14](../../docs/architecture/contracts/ROI_WORKFLOW.md#1014-shutdown-lifecycle-statistics) |
| Синхронизация, режим Profiling | Распределения времени ожидания и удержания блокировок в Cache, ожидание в ResourceBudget и Scheduler | [Synchronization Profiling](../../docs/architecture/contracts/ROI_WORKFLOW.md#дополнительная-диагностика-вопросов-15-утверждено) |

Режимы Normal, Diagnostic и Profiling используют общие источники
показателей. Детализация и история зависят от режима согласно
[ADR-048](../../docs/adr/ADR-048-performance.md) и
[общим правилам диагностики](../../docs/architecture/contracts/ROI_WORKFLOW.md#дополнительная-диагностика-вопросов-15-утверждено).

## Acceptance Criteria

- AC-01: Главное окно сразу открывается развёрнутым, меню доступно.
  Help → About IQScope показывает BuildInfo текущего бинарника,
  включая Git SHA там, где он известен.
- AC-02: View → Performance Monitor открывает справа и скрывает панель.
  Вкладки переключают группы метрик. Панель отстыковывается, возвращается
  в док, а в отдельном окне можно включить и выключить «Поверх окон».
  Обновление показателей сохраняет отзывчивость главного окна.
- AC-03: Панель отображает значения из доступных источников. Для недоступных
  показателей явно указано их состояние, включая сборку без источников метрик.

## Progress

Владелец согласовал разовое исключение из [порядка 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md):
добавить Help → About IQScope до SystemInfo. Действие меню и диалог
переиспользуют API [BuildInfo](../../docs/architecture/systems/BUILD_INFO.md#l2-build-info)
в [точке входа Qt](../../src/app/main.cpp). SystemInfo остаётся следующим
инкрементом по 11.28.

Владелец согласовал реализацию первого GUI-инкремента: развёрнутое главное
окно, правая отстыковываемая панель с вкладками и опцией «Поверх окон».
Полный CI для этого изменения не требуется. Реализованы панель и живые
показания памяти процесса. Остальные вкладки показывают Unavailable
до подключения источников.

Для `24375986dbe05b921b6afd1a4dcae0b68a65c3dc`
[скрипт release](../../scripts/build_local_release.sh) собрал бинарник
в контейнере Ubuntu 22.04 и запустил на хосте `iqscope --smoke-test`
с `QT_QPA_PLATFORM=offscreen`. Проверка открыла About через действие
меню, нашла диалог и сверила показанный Git SHA с BuildInfo.
[CTest Viewer.Startup](../../CMakeLists.txt) использует тот же режим.
Запись подтверждает только release smoke на указанном SHA.
[Итог прогона](../../PROGRESS.md#active-work).

## Architecture Coverage

Performance Monitor регистрируется как Qt-потребитель диагностических
снимков с собственным жизненным циклом панели. Метрики процесса читаются
из существующего ProcessMemoryStats вне GUI; учёт ресурсов и API BuildInfo
переиспользуются без изменения. Связи L1–L3:
[карта механизмов](../../docs/architecture/SYSTEM_MAP.md#mechanisms) и
[карточка панели](../../docs/architecture/systems/PERFORMANCE_MONITOR.md).

L1 и L2 отражают частичную реализацию. L3 описывает принятый интерфейс панели;
L4 — [Qt-код](../../src/app/PerformanceMonitorDock.cpp),
[подключение в приложении и smoke](../../src/app/main.cpp) и
[результат проверки](#проверка-базовой-панели). Сверка цепочки выполнена
для реализованного инкремента.

## Проверка базовой панели

`./scripts/build_local_release.sh` собрал
`639ee0cf593682c90e3b0ee7779fe1a0ff5ca5c2` в Ubuntu 22.04 (Qt 6.2.4)
и запустил `iqscope --smoke-test` с `QT_QPA_PLATFORM=offscreen` на хосте.
PASS: развёрнутый старт, меню View, панель справа, смена вкладки, живой
RSS, отстыковка, Qt-флаг Always on top в обоих состояниях, возврат в док,
закрытие и повторное открытие, Help → About с точным Git SHA.
Поведение оконного менеджера проверкой offscreen не покрыто.
Адресные clang-format и Lizard в `iqscope-ci:2` прошли. Полный CI не запускался.
