# FFT/STFT и спектральная сетка

- Design: Accepted
- Implementation: Partial
- Verification: Partial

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
