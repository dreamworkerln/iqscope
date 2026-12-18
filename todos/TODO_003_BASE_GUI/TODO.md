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
- Предлагаемый вид — правая панель, скрытая при запуске. Для первого
  отображения можно использовать [существующие метрики процесса](../../include/iqscope/resources/ProcessMemoryStats.hpp):
  текущий и пиковый RSS. FPS, время кадра, FFT/s и пропускную способность IQ
  добавлять по мере появления источников согласно [ADR-048](../../docs/adr/ADR-048-performance.md).
- Сбор новых метрик, SystemInfo, компоновка приборов Viewer и реализация
  Self Benchmark оформляются отдельно. Help → Benchmark предусмотрен
  [контрактом 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md)
  как отдельное действие для запуска измерений и просмотра результатов.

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
