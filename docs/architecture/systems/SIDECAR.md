# Sidecar и метаданные записи

## L2 sidecar

- Design: Accepted
- Implementation: Implemented
- Verification: Partial
- Scope: Модель recording v1, JSON codec, read-only preflight и сохранение метаданных.

### Purpose and capabilities

Прочитать и проверить sidecar, сохранить изменения метаданных сессии.

### Owner and boundaries

Qt-free IO владеет моделью. Qt application преобразует JSON и хранит метаданные открытой сессии.

### Interfaces

SidecarRecording, SidecarCodec, SidecarFile, RecordingMetadataStore.

### Reuse / extension points

Для полей записи использовать существующую модель и store; запись потока и recovery рассматриваются отдельно.

### Сохранённое описание и навигация

### Назначение и границы

Модель `SidecarRecording` принадлежит Qt-free IO. В прикладном слое
`SidecarCodec` преобразует JSON, `SidecarFile` проверяет файл и его sidecar,
а `RecordingMetadataStore` владеет состоянием метаданных и сохраняет изменения.
Запись потока I/Q и восстановление записи описаны отдельными решениями.

### Переиспользование и проверки

- [Формат, проверки и границы владения](../../SIDECAR.md).
- [Модель](../../../include/iqscope/io/SidecarRecording.hpp), [codec](../../../src/app/SidecarCodec.hpp), [preflight](../../../src/app/SidecarFile.hpp), [store](../../../src/app/RecordingMetadataStore.hpp).
- [Тесты модели](../../../tests/unit/io/SidecarRecordingTest.cpp), [codec](../../../tests/unit/app/SidecarCodecTest.cpp), [preflight](../../../tests/unit/app/SidecarFileTest.cpp), [store](../../../tests/unit/app/RecordingMetadataStoreTest.cpp).

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Формат sidecar и правила сохранения](../../SIDECAR.md) |
| Source | [Прикладной store](../../../src/app/RecordingMetadataStore.cpp) |
| Tests | [Тесты store](../../../tests/unit/app/RecordingMetadataStoreTest.cpp) |
| Evidence | [Исторические результаты с ограничениями](../../history/PROGRESS.md) |
| ADR | [Sidecar](../../adr/ADR-034-sidecar.md) |
