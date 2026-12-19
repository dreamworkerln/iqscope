# Прототип спектрограммы Viewer

## Metadata

```json
{
  "id": "TODO_017",
  "title": "Прототип спектрограммы Viewer",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "viewer-presentation", "action": "EXTEND"},
      {"id": "stft-prefetch-lod", "action": "REUSE"},
      {"id": "iq-synthesizer", "action": "REUSE"},
      {"id": "performance-monitor", "action": "EXTEND"},
      {"id": "application-shutdown", "action": "EXTEND"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подключить STFT-пайплайн к одному интерактивному прибору на синтетическом I/Q.

## Scope

Один прибор с временной осью, частотной шкалой, синтетическим тоном и ЛЧМ.
Растровое представление прототипа использует индексированные изображения
Qt. Согласованный GPU renderer и дизайн рабочего пространства относятся
к отдельным инкрементам.

## Acceptance Criteria

- AC-01: Синтетический тон и ЛЧМ отображаются на частотно-временной
  плоскости. Колесо и кнопки изменяют масштаб, перетаскивание смещает время.
- AC-02: Данные подаются через общий STFT pipeline. Видимая область имеет
  приоритет. Sparse Preview явно обозначен до уточнения. Смена палитры
  или порога dBFS не меняет физические ключи расчёта.
- AC-03: Performance Monitor показывает снимки Viewer и Quick по выбору.
  Штатное закрытие дожидается завершения фонового STFT pipeline.

## Progress

Подключены первый прибор, синтетические источники и управление видом.
Viewer.Startup дополнен ожиданием первого точного изображения STFT.

## Architecture Coverage

Расширены [Viewer](../../docs/architecture/systems/PLANNED.md#l2-viewer-presentation),
[Performance Monitor](../../docs/architecture/systems/PERFORMANCE_MONITOR.md)
и [завершение приложения](../../docs/architecture/systems/APPLICATION_SHUTDOWN.md).
Переиспользованы [предвыборка и LOD](../../docs/architecture/systems/STFT_PREFETCH_LOD.md)
и [синтезатор](../../docs/architecture/systems/IQ_SYNTHESIZER.md).
L4: [прототип](../../src/app/SpectrogramPrototype.cpp) и
[подключение и smoke](../../src/app/main.cpp).
