# Sidecar и метаданные записи

- Design: Accepted
- Implementation: Implemented
- Verification: Partial
- Scope: модель recording v1, JSON codec, read-only preflight и сохранение метаданных через store.

## Назначение и границы

Модель `SidecarRecording` принадлежит Qt-free IO. В прикладном слое
`SidecarCodec` преобразует JSON, `SidecarFile` проверяет файл и его sidecar,
а `RecordingMetadataStore` владеет состоянием метаданных и сохраняет изменения.
Запись потока I/Q и восстановление записи описаны отдельными решениями.

## Переиспользование и проверки

- [Формат, проверки и границы владения](../../SIDECAR.md).
- [Модель](../../../include/iqscope/io/SidecarRecording.hpp), [codec](../../../src/app/SidecarCodec.hpp), [preflight](../../../src/app/SidecarFile.hpp), [store](../../../src/app/RecordingMetadataStore.hpp).
- [Тесты модели](../../../tests/unit/io/SidecarRecordingTest.cpp), [codec](../../../tests/unit/app/SidecarCodecTest.cpp), [preflight](../../../tests/unit/app/SidecarFileTest.cpp), [store](../../../tests/unit/app/RecordingMetadataStoreTest.cpp).
