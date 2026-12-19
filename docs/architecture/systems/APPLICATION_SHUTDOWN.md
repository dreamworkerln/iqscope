# Штатное завершение приложения

## L2 application-shutdown

- Design: Accepted
- Implementation: Partial
- Verification: Not tested
- Scope: Завершение фоновых задач до выхода Qt event loop.

### Purpose and capabilities

Прекратить запуск новых фоновых задач при закрытии, дождаться
кооперативной отмены и освобождения ресурсов.

### Owner and boundaries

Главное окно координирует закрытие. Benchmark, Performance Monitor и
спектрограмма владеют собственными фоновыми задачами.

### Interfaces

Закрытие главного окна запускает штатное завершение. Строка состояния
показывает ожидание после одной секунды. После пяти и тридцати секунд
предупреждения передаются Logger. Повторное закрытие продолжает ожидание.

### Reuse / extension points

Используются stop_token, текущий механизм сохранения отчёта Quick,
ограниченный отбор показаний памяти и Logger.

### Implementation scope

Проверяются доставка финальных Qt-событий и остановка обоих пулов
через QThreadPool::waitForDone(0). Спектрограмма снимает подписки и
завершает STFT pipeline вне GUI-потока. Full Span и I/Q Waveform отменяют
чтение и завершают фоновые вычисления до выхода. Главный event loop работает до
выполнения этих условий. Подключение экспорта и GPU предстоит.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Штатное завершение и критерии](../contracts/ROI_WORKFLOW.md#1015-критерии-успешного-штатного-завершения) |
| Source | [Главное окно](../../../src/app/main.cpp) |
| Source | [Benchmark](../../../src/app/BenchmarkDialog.cpp) |
| Source | [Performance Monitor](../../../src/app/PerformanceMonitorDock.cpp) |
| Tests | [Viewer.Startup — штатное закрытие без прогона Benchmark](../../../CMakeLists.txt) |
| Evidence | None: сценарий закрытия пока не запускался |
| ADR | N/A: согласованный порядок описан в разделе 10 |
