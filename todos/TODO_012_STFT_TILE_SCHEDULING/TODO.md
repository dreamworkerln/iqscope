# STFT-тайлы, пул FFT и TaskScheduler

## Metadata

```json
{
  "id": "TODO_012",
  "title": "STFT-тайлы, пул FFT и TaskScheduler",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {"id": "typed-cache", "action": "EXTEND"},
      {"id": "spectral", "action": "EXTEND"},
      {"id": "fft-context-pool", "action": "EXTEND"},
      {"id": "task-scheduler", "action": "EXTEND"},
      {"id": "resource-budget", "action": "REUSE"}
    ],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подключить версионные STFT-тайлы к Typed Cache, добавить ограниченный пул FFT-контекстов и приоритетное планирование вычислений.

## Scope

Выполнить этапы 11.26.3–5 по
[контракту Cache/Scheduler](../../docs/architecture/contracts/CACHE_SCHEDULER.md):
версионные STFT-тайлы, пул FFT-контекстов и TaskScheduler.
Дедупликация подписок, предвыборка, LOD и отрисовка относятся к следующим
этапам.

## Acceptance Criteria

- AC-01: STFT-тайлы имеют физический ключ, ограниченный размер и не
  читают неполные кадры. Дописывание сохраняет завершённый тайл,
  изменившийся хвост заменяется без изменения старых lease.
- AC-02: Контексты используются эксклюзивно, возвращаются в ограниченный
  пул и сохраняют учёт памяти до уничтожения. Уменьшение лимита
  не прерывает активные lease.
- AC-03: Приоритетный TaskScheduler принимает только ограниченное число
  заданий, выполняет вычисления вне GUI, допускает по памяти и
  контекстам и поддерживает кооперативную отмену.

## Progress

Владелец поручил выполнить все три этапа.
Реализован сквозной расчёт STFT-тайла через Scheduler, FFT-пул и Typed
Cache. В Quick добавлен Scheduled STFT Tiles. Он измеряет подачу задания,
допуск, расчёт и публикацию тайлов. Тесты, бенчмарки и CI не запускались.

## Architecture Coverage

Инкремент дополняет typed-cache, spectral, fft-context-pool и task-scheduler
в [карте L1](../../docs/architecture/SYSTEM_MAP.md#mechanisms).
Переиспользуется ресурсный учёт. Поведение задаёт
[контракт Cache/Scheduler](../../docs/architecture/contracts/CACHE_SCHEDULER.md).

L4: [планы и кэш тайлов](../../src/core/fft/StftTile.cpp),
[FFT-пул](../../src/core/fft/FftContextPool.cpp),
[планировщик](../../src/app/TaskScheduler.cpp),
[путь расчёта](../../src/app/StftTilePipeline.cpp) и
[бенчмарк](../../src/app/BenchmarkCore.cpp).

Источник передаёт монотонную ревизию. При append-only он сохраняет
ревизию, при изменении существующих данных повышает её. Внешний
владелец резерва или lease уведомляет Scheduler об освобождении
ресурсов. Завершение заданий и возврат их ресурсов уведомляются
автоматически.
