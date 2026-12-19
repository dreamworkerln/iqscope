# Self Benchmark: измерения FFT и STFT

## Metadata

```json
{
  "id": "TODO_008",
  "title": "Self Benchmark: измерения FFT и STFT",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "self-benchmark", "action": "EXTEND"},
      {"id": "spectral", "action": "REUSE"},
      {"id": "iq-synthesizer", "action": "REUSE"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подключить в профиле Quick реальные измерения FFTW и STFT на воспроизводимом синтетическом I/Q.

## Scope

Расширить Quick в [Self Benchmark](../../docs/architecture/contracts/SELF_BENCHMARK.md)
после [первого BenchmarkRunner](../TODO_006_BENCHMARK_RUNNER/TODO.md).
Переиспользовать [производственные FFT/STFT](../../docs/architecture/systems/SPECTRAL.md)
и существующий путь отмены и отчётности.

Измерения первого инкремента:

- FFT: время одного преобразования и FFT/s для 1024, 4096 и 16384 отсчётов.
  Создание плана, подготовка входа и прогрев вне измеряемого участка.
- STFT: кадров/с и время обработки блока кадров. Первый вариант — FFT 4096,
  шаг 1024, окно Hann и ограниченный блок кадров. В отчёте указать, что
  замер включает чтение синтетического источника, окно, FFT и расчёт
  спектральных значений через StftEngine.
- Для обоих сценариев использовать воспроизводимый I/Q из
  [прототипа синтезатора](../TODO_009_IQ_SYNTHESIZER_PROTOTYPE/TODO.md).
  Сохранять параметры сигнала, настройки workload, число наблюдений и
  длительности. Раздельно показывать единицы и результаты FFT и STFT.
- Измерение конкуренции ResourceBudget, чтение реального файла,
  отрисовка и новые профили Benchmark остаются следующими шагами.

## Acceptance Criteria

- AC-01: Сценарий FFT/STFT запускается в Quick из существующего диалога
  и выполняет реальные операции FftContext и StftEngine.
- AC-02: Отчёт различает стоимость FFT и STFT, содержит параметры входа,
  настройки, число измерений и их единицы.
- AC-03: Измерение выполняется вне GUI, использует ограниченные входы и
  рабочую память. При отмене сохраняются завершённые наблюдения.

## Progress

Владелец поручил продолжить с FFT/STFT Benchmark после реализации
прототипа I/Q-синтезатора. Тесты и CI для этого изменения не запускаются.
Реализованы три размера FFT и блоки по 16 кадров STFT. FFT использует
тон 6 кГц, а STFT — ЛЧМ от −12 до +12 кГц. Частота дискретизации 96 кГц.
Можно запустить FFT/STFT отдельно или вместе с ResourceBudget. Отчёт
с несколькими случаями использует схему 2. Отчёт запуска только
ResourceBudget сохраняет схему 1.

## Architecture Coverage

Инкремент расширяет механизм [Self Benchmark](../../docs/architecture/systems/PLANNED.md#l2-self-benchmark)
из [карты L1](../../docs/architecture/SYSTEM_MAP.md#mechanisms).
Переиспользуются производственные [FFT/STFT](../../docs/architecture/systems/SPECTRAL.md)
и [I/Q-синтезатор](../../docs/architecture/systems/IQ_SYNTHESIZER.md).
Рабочий сценарий и отчёт опираются на
[контракт 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md).

L4: [измерения](../../src/app/BenchmarkSpectral.cpp),
[подключение в диалоге](../../src/app/BenchmarkDialog.cpp) и
[отчёт](../../src/app/BenchmarkReport.cpp).
