# Диапазонное чтение I/Q

- Design: Accepted
- Implementation: Implemented
- Verification: Partial
- Scope: чтение неизменяемого raw CF32_LE, подсказки GQRX и тестовый диапазонный источник.

## Назначение и границы

Qt-free IO предоставляет диапазонный доступ через `IIqDataSource`. `RawIqFile`
открывает файл только для чтения, а `SampleBlock` удерживает память блока
на время использования. Парсер GQRX извлекает подсказки из имени файла.
`SyntheticIqSource` находится в тестах и моделирует диапазонное чтение.
Для живого потока предусмотрен отдельный контракт ADR-032.

## Переиспользование и проверки

- [Контракт чтения и результаты проверок](../../IO.md), [ADR-032](../../adr/ADR-032-iq-source.md).
- [API IO](../../../include/iqscope/io), [реализация](../../../src/core/io).
- [Unit-тесты IO](../../../tests/unit/io), [интеграция чтения с FFT/STFT](../../../tests/integration/FftStftIntegrationTest.cpp).
