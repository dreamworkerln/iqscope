# Диапазонное чтение I/Q

## L2 iq-io

- Design: Accepted
- Implementation: Implemented
- Verification: Partial
- Scope: Чтение неизменяемого raw CF32_LE, подсказки GQRX и тестовый диапазонный источник.

### Purpose and capabilities

Открытие записи на чтение и получение диапазона комплексных отсчётов.

### Owner and boundaries

RawIqFile владеет доступом к файлу, SampleBlock удерживает данные блока. Live-источник имеет отдельный контракт.

### Interfaces

IIqDataSource, RawIqFile, SampleBlock и парсер подсказок GQRX.
I/Q Waveform читает видимый диапазон ограниченными блоками и
возвращает экстремумы I и Q с абсолютными границами интервалов.

### Reuse / extension points

Для новых источников проверить диапазонный интерфейс; SyntheticIqSource использовать только в тестах.

### Сохранённое описание и навигация

### Назначение и границы

Qt-free IO предоставляет диапазонный доступ через `IIqDataSource`. `RawIqFile`
открывает файл только для чтения, а `SampleBlock` удерживает память блока
на время использования. Парсер GQRX извлекает подсказки из имени файла.
`SyntheticIqSource` находится в тестах и моделирует диапазонное чтение.
Для живого потока предусмотрен отдельный контракт ADR-032.

### Переиспользование и проверки

- [Контракт чтения и результаты проверок](../../IO.md), [ADR-032](../../adr/ADR-032-iq-source.md).
- [API IO](../../../include/iqscope/io), [реализация](../../../src/core/io).
- [Unit-тесты IO](../../../tests/unit/io), [интеграция чтения с FFT/STFT](../../../tests/integration/FftStftIntegrationTest.cpp).

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракт диапазонного чтения](../../IO.md) |
| Source | [RawIqFile.cpp](../../../src/core/io/RawIqFile.cpp) |
| Source | [Чтение I/Q Waveform](../../../src/core/io/IqWaveform.cpp) |
| Tests | [Покрытие интервалов и экстремумы I/Q](../../../tests/unit/io/IqWaveformTest.cpp) |
| Tests | [RawIqFileTest.cpp](../../../tests/unit/io/RawIqFileTest.cpp) |
| Evidence | [Проверка и границы инкремента](../../IO.md#проверка-и-границы-инкремента) |
| ADR | [Диапазонный источник I/Q](../../adr/ADR-032-iq-source.md) |
