# Self Benchmark: диалог запуска

## Metadata

```json
{
  "id": "TODO_005",
  "title": "Self Benchmark: диалог запуска",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [{"id": "self-benchmark", "action": "EXTEND"}],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подготовить диалог Help → Benchmark для выбора профиля и сценариев по контракту 11.28.

## Scope

Создать отдельное немодальное окно Help → Benchmark… по
[контракту 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md) и
[карточке Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark).

Согласованный первый экран:

- Сверху выбор профиля Quick / Standard / Extended. Это профили встроенного
  Benchmark.
- Ниже список сценариев с состоянием доступности. Первыми планируются
  FFT/STFT и ResourceBudget. Пока сценарий не подключён, он помечен
  Not supported и недоступен для выбора.
- Run доступна только при наличии хотя бы одного выбранного исполняемого
  сценария. После подключения BenchmarkRunner окно сможет показывать
  прогресс, отмену, результат и путь к отчёту.

BenchmarkRunner, реализация измерений, опция расширенной диагностики и
запись отчётов подключаются следующими шагами. Будущий отчёт переиспользует
существующие BuildInfo и SystemInfo.

## Acceptance Criteria

- AC-01: Help → Benchmark… открывает немодальное окно. Главное окно
  остаётся доступным.
- AC-02: Доступен выбор профиля Quick, Standard или Extended. Для
  неподключённых сценариев явно указано, что измерение недоступно.
- AC-03: При отсутствии доступных выбранных сценариев Run выключена.
  Интерфейс не создаёт отчёт и не показывает результат без измерения.

## Progress

По умолчанию сценарии выключены. Select All выбирает доступные сценарии
текущего профиля, Clear Selection снимает выбор.

Владелец согласовал первый экран и поручил реализацию.
Реализованы окно и действие меню, профили и список недоступных сценариев.
Запуск измерений ожидает BenchmarkRunner и реализации сценариев. Тесты
не запускались.

## Architecture Coverage

Инкремент развивает существующий механизм self-benchmark. [Карта L1](../../docs/architecture/SYSTEM_MAP.md#mechanisms)
ведёт к [карточке L2](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark).
Поведение диалога опирается на [контракт 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md) (L3).

Реализация L4: [диалог](../../src/app/BenchmarkDialog.cpp) и
[действие меню](../../src/app/main.cpp).
