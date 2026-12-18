# Базовый GUI IQScope

## Metadata

```json
{
  "id": "TODO_003",
  "title": "Базовый GUI IQScope",
  "design": "DRAFT",
  "execution": "OPEN",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "UNASSESSED",
    "mechanisms": [],
    "result": "NOT_RUN"
  },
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
- Предлагаемый вид — правая панель, скрытая при запуске. Состав метрик
  определяют уже согласованные ADR и контракты, перечисленные ниже.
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

## Первый экран — предложение

- View → Performance Monitor открывает правую панель. При старте она скрыта.
  Закрытие панели и пункт меню управляют одной и той же видимостью.
- Первая группа — «Память процесса». Вверху текущий и пиковый RSS. Ниже,
  в сворачиваемых деталях, anonymous/file RSS, PSS, swap и virtual size.
  Источник — существующий
  [ProcessMemoryStats](../../include/iqscope/resources/ProcessMemoryStats.hpp).
  Если конкретное поле недоступно, показать «недоступно».
- Читать данные вне GUI, пока панель видна. Не накапливать запросы,
  если предыдущий замер ещё идёт. Обновлять показания до 2 раз в секунду
  согласно [ADR-044](../../docs/adr/ADR-044-notifications.md).
- Группы добавляются по мере подключения источников. Managed RAM показывать
  по снимку рабочего ResourceBudget приложения, когда такой источник будет
  подключён. Память процесса остаётся отдельной группой.

## Acceptance Criteria

- AC-01. Главное окно сразу открывается развёрнутым, меню доступно.
  Help → About IQScope показывает BuildInfo текущего бинарника,
  включая Git SHA там, где он известен.
- AC-02. Панель Performance Monitor можно открыть и скрыть из меню.
  Обновление доступных показателей сохраняет отзывчивость главного окна.
- AC-03. Панель отображает значения из доступных источников. Для недоступных
  показателей явно указано их состояние, включая сборку без источников метрик.

## Progress

Владелец согласовал разовое исключение из [порядка 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md):
добавить Help → About IQScope до SystemInfo. Действие меню и диалог
переиспользуют API [BuildInfo](../../docs/architecture/systems/BUILD_INFO.md#l2-build-info)
в [точке входа Qt](../../src/app/main.cpp). SystemInfo остаётся следующим
инкрементом. Дизайн панели Performance Monitor остаётся черновиком.

Для `24375986dbe05b921b6afd1a4dcae0b68a65c3dc`
[скрипт release](../../scripts/build_local_release.sh) собрал бинарник
в контейнере Ubuntu 22.04 и запустил на хосте `iqscope --smoke-test`
с `QT_QPA_PLATFORM=offscreen`. Проверка открыла About через действие
меню, нашла диалог и сверила показанный Git SHA с BuildInfo.
[CTest Viewer.Startup](../../CMakeLists.txt) использует тот же режим.
Запись подтверждает только release smoke на указанном SHA.
[Итог прогона](../../PROGRESS.md#active-work).
