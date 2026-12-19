# Штатное завершение фоновых задач IQScope

## Metadata

```json
{
  "id": "TODO_016",
  "title": "Штатное завершение фоновых задач IQScope",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "application-shutdown", "action": "NEW"},
      {"id": "self-benchmark", "action": "EXTEND"},
      {"id": "performance-monitor", "action": "EXTEND"},
      {"id": "logging", "action": "REUSE"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Остановить фоновые задачи Benchmark и отбор метрик до выхода из Qt event loop.

## Scope

Штатное закрытие главного окна с уже существующими задачами
Benchmark и Performance Monitor по [разделу 10](../../docs/architecture/contracts/ROI_WORKFLOW.md).
Интеграция источников Viewer, GPU и экспорта выполняется по мере их появления.

## Acceptance Criteria

- AC-01: Закрытие блокирует новые запуски Benchmark, запрашивает отмену
  текущего прогона и останавливает таймер отбора метрик.
- AC-02: Приложение обрабатывает Qt-события, пока сохраняется отчёт и
  реально завершаются оба пула. Повторный запрос закрытия безопасен.
- AC-03: Длительное закрытие показывает причину ожидания, а итоговая
  длительность и ошибки сохранения отчёта попадают в журнал приложения.

## Progress

Подключены отмена и опрос завершения фактической работы пулов.
Viewer.Startup использует штатное закрытие окна. Автоматические тесты, Benchmark, GUI и CI не запускались.

## Architecture Coverage

Новый механизм [Application Shutdown](../../docs/architecture/systems/APPLICATION_SHUTDOWN.md)
подключён к [главному окну](../../src/app/main.cpp).
Расширены [Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark)
и [Performance Monitor](../../docs/architecture/systems/PERFORMANCE_MONITOR.md),
переиспользован [Logger](../../docs/architecture/systems/LOGGING.md).
