# Self Benchmark: первый запуск и отчёт

## Metadata

```json
{
  "id": "TODO_006",
  "title": "Self Benchmark: первый запуск и отчёт",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "self-benchmark", "action": "EXTEND"},
      {"id": "resource-budget", "action": "REUSE"},
      {"id": "build-info", "action": "REUSE"},
      {"id": "system-info", "action": "REUSE"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подключить BenchmarkRunner к диалогу, выполнить первый реальный сценарий и сохранить отчёт по контракту 11.28.

## Scope

Расширить [диалог Help → Benchmark](../TODO_005_BENCHMARK_DIALOG/TODO.md)
первым рабочим запуском по [контракту 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md).

- BenchmarkRunner управляет одним активным запуском вне GUI-потока.
  Диалог показывает ход выполнения и запрашивает кооперативную отмену.
- Первый профиль — Quick с одним реальным сценарием
  ResourceBudget reserve/release. Использовать текущий ResourceBudget
  с изолированным состоянием для измерения операций учёта. Измерять
  реальное время и число операций. FFT/STFT, измерение конкуренции и пока
  неподключённые профили остаются недоступными.
- Для каждого запуска сохранять локально отдельный каталог с
  `report.json`, `report.html` и кратким `benchmark.log`. В отчёт входят
  BuildInfo, снимок SystemInfo, профиль, сценарий, параметры и результат.
  После записи отчёта упаковывать каталог в ZIP. В окне показывать путь
  к отчёту и архиву.
- Сохранение отменённого или аварийного прогона фиксирует доступные данные
  и фактический статус. Ошибка упаковки не удаляет готовый отчёт.

## Acceptance Criteria

- AC-01: Help → Benchmark запускает один выбранный сценарий в фоне.
  Повторный запуск в этот момент недоступен. Отмена завершает работу
  кооперативно, главное окно остаётся доступным.
- AC-02: Quick даёт реальные значения времени и числа операций
  ResourceBudget. Из отчёта можно определить параметры сценария и ревизию
  бинарника. Недоступные сценарии не выглядят как выполненные.
- AC-03: Результат и диагностика сохранения доступны из диалога. У каждого
  запуска отдельные локальные каталог и архив. При отмене или ошибке
  сохраняются доступные сведения и соответствующий статус.

## Progress

Владелец поручил подключить Quick с ResourceBudget, отменой и отчётом.
Тесты и CI для этого изменения не запускаются.
Реализован Quick: 4096 пар для прогрева и до 10 измеряемых серий по 300 000
пар reserve/release, резерв 4096 байт, лимит 1 МиБ. Сценарий измеряет
учёт ResourceBudget без выделения полезной нагрузки. В рамках отмены
сохраняются уже измеренные пары. Результат проверки исполнения не заявлен.

## Architecture Coverage

Инкремент расширяет механизм [Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark)
из [карты L1](../../docs/architecture/SYSTEM_MAP.md#mechanisms).
Переиспользуются ResourceBudget для измеряемой операции, BuildInfo и
SystemInfo для происхождения результата. Поведение задаёт
[контракт 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md).

L4: [диалог](../../src/app/BenchmarkDialog.cpp),
[BenchmarkRunner и сценарий](../../src/app/BenchmarkRunner.cpp),
[запись отчёта и ZIP](../../src/app/BenchmarkReport.cpp).
