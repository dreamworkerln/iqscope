# FFT/STFT и спектральная сетка

## L2 spectral

- Design: Accepted
- Implementation: Partial
- Verification: Partial
- Scope: FFTW, окна, спектральные шкалы, сетки и выборочный расчёт.

### Purpose and capabilities

Плоский спектр, FFT выделения и синхронный расчёт STFT.

### Owner and boundaries

Qt-free FFTW слой. Viewer, тайлы и планирование относятся к другим границам.

### Interfaces

FftContext, Spectrum, StftEngine, SelectionFft, сетки времени и частоты.

### Reuse / extension points

В будущих тайлах и пуле контекстов использовать текущие преобразования и сетки.

### Implementation scope

Синхронный расчёт, тайлы и пул контекстов реализованы.
[Тайлы с временным LOD](STFT_PREFETCH_LOD.md) доступны через STFT pipeline.
Full Span строит обзор однородного сегмента или заданного диапазона у
фронта Replay. Результат содержит максимум и среднее линейной мощности
по окнам Ханна. Обработка использует ограниченные блоки STFT; при
неполном хвосте последнее полное окно выравнивается по концу диапазона.

### Сохранённое описание и навигация

Qt-free FFTW слой предоставляет FftContext, окна, нормализацию,
плоские спектры, сетки частот и времени и выборочный расчёт. Перед добавлением
тайлов или пула проверить переиспользование
[API](../../../include/iqscope/fft) и [реализации](../../../src/core/fft).

- [Нормализация мощности](../../adr/ADR-022-power-normalization.md),
  [FFTW и время жизни контекстов](../../adr/ADR-020-fftw-contexts.md),
  [сетка FFT/STFT](../../adr/ADR-041-stft-grid.md).
- [Тайлы, ключи и ресурсный контракт](../contracts/CACHE_SCHEDULER.md).
- [Unit tests](../../../tests/unit/fft) и [интеграция](../../../tests/integration/FftStftIntegrationTest.cpp).
- [История реализованных инкрементов и проверок](../../history/PROGRESS.md).

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Согласованные спектральные контракты](#l3-spectral) |
| Source | [StftEngine.cpp](../../../src/core/fft/StftEngine.cpp) |
| Source | [FullSpanSpectrum.cpp](../../../src/core/fft/FullSpanSpectrum.cpp) |
| Tests | [StftEngineTest.cpp](../../../tests/unit/fft/StftEngineTest.cpp) |
| Evidence | [Исторические результаты с ограничениями](../../history/PROGRESS.md) |
| ADR | [Сетка FFT/STFT](../../adr/ADR-041-stft-grid.md) |
| ADR | [Контексты FFTW](../../adr/ADR-020-fftw-contexts.md) |

## L3 spectral

Каноническая [сетка FFT/STFT](../../adr/ADR-041-stft-grid.md), [нормализация мощности](../../adr/ADR-022-power-normalization.md) и [время жизни контекстов](../../adr/ADR-020-fftw-contexts.md).
