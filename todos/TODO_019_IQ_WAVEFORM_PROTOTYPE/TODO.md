# Прототип I/Q Waveform Viewer

## Metadata

```json
{
  "id": "TODO_019",
  "title": "Прототип I/Q Waveform Viewer",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-20",
  "updated": "2026-12-20",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "viewer-presentation", "action": "EXTEND"},
      {"id": "iq-io", "action": "EXTEND"},
      {"id": "iq-synthesizer", "action": "REUSE"},
      {"id": "application-shutdown", "action": "EXTEND"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подключить третью вкладку с I/Q осциллограммой и независимым временным viewport.

## Scope

Третья вкладка использует общий выбор синтетического сигнала. Временная
навигация независима. Передача выделения и рабочее пространство приборов
рассматриваются по [TODO_007](../TODO_007_VIEWER_WORKSPACE/TODO.md).

## Acceptance Criteria

- AC-01: I и Q отображаются разными кривыми на общей временной оси.
- AC-02: Колесо и кнопки изменяют масштаб, перетаскивание и стрелки
  сдвигают временной диапазон.
- AC-03: Приближение позволяет увидеть фактические отсчёты. Обзор
  сохраняет минимумы и максимумы по обоим каналам.
- AC-04: Смена вида отменяет устаревшие чтения. Штатное закрытие
  дожидается остановки фоновой задачи.

## Progress

Подключены вкладка, фоновое чтение и отображение. Viewer.Startup
проверяет готовность, зум и прокрутку. Добавлены проверки экстремумов
и исходных отсчётов.

После проверки пользователем устранён полный пересчёт при сдвиге.
Окно переиспользует готовые тайлы, а новые рассчитываются пулом до
четырёх воркеров. Добавлены проверки переиспользования при сдвиге
и одновременного чтения независимых тайлов.

## Architecture Coverage

Расширены [Viewer](../../docs/architecture/systems/PLANNED.md#l2-viewer-presentation),
[диапазонное чтение](../../docs/architecture/systems/IQ_IO.md)
и [завершение приложения](../../docs/architecture/systems/APPLICATION_SHUTDOWN.md).
Переиспользован [синтезатор I/Q](../../docs/architecture/systems/IQ_SYNTHESIZER.md).
L4: [график](../../src/app/WaveformPrototype.cpp),
[чтение и редукция](../../src/core/io/IqWaveform.cpp),
[регрессии](../../tests/unit/io/IqWaveformTest.cpp) и
[тесты тайлов](../../tests/unit/app/WaveformTilesTest.cpp).
