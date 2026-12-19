# Прототип Full Span Viewer

## Metadata

```json
{
  "id": "TODO_018",
  "title": "Прототип Full Span Viewer",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "viewer-presentation", "action": "EXTEND"},
      {"id": "spectral", "action": "EXTEND"},
      {"id": "iq-synthesizer", "action": "REUSE"},
      {"id": "application-shutdown", "action": "EXTEND"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Добавить обзорный спектр по общей синтетической записи и переключение приборов вкладками.

## Scope

Обзор синтетической записи по всей полосе и переключение двух прототипов.
Предпочтительный вариант будущей компоновки, связь приборов и выделение
рассматриваются отдельно по [TODO_007](../TODO_007_VIEWER_WORKSPACE/TODO.md).

## Acceptance Criteria

- AC-01: Вкладки Spectrogram и Full Span используют один синтетический
  источник с общим переключателем тон/ЛЧМ.
- AC-02: Full Span в фоне рассчитывает Peak hold и Mean power для всех
  окон записи и показывает их на полной шкале частот.
- AC-03: Быстрая смена источника не публикует устаревшие данные. Штатное
  закрытие запрашивает отмену и дожидается завершения вычисления.

## Progress

Вкладка подключена вместе с общей настройкой сигнала. Viewer.Startup
проверяет показ ЛЧМ и появление пика тона 6 кГц после смены источника.

## Architecture Coverage

Расширены [Viewer](../../docs/architecture/systems/PLANNED.md#l2-viewer-presentation),
[спектральный слой](../../docs/architecture/systems/SPECTRAL.md)
и [завершение приложения](../../docs/architecture/systems/APPLICATION_SHUTDOWN.md).
Переиспользован [синтезатор](../../docs/architecture/systems/IQ_SYNTHESIZER.md).
L4: [график](../../src/app/FullSpanPrototype.cpp),
[обзорный расчёт](../../src/core/fft/FullSpanSpectrum.cpp) и
[подключение и smoke](../../src/app/main.cpp).
