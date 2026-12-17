# Логирование и интеграция с Qt

## L2 logging

- Design: Accepted
- Implementation: Implemented
- Verification: Partial
- Scope: Базовый логгер, ограниченная очередь, файловый backend, Qt bridge и настройки.

### Purpose and capabilities

Запись диагностических сообщений с ограниченной очередью и интеграцией Qt.

### Owner and boundaries

Очередь и backend принадлежат Logger, Qt bridge и настройки — прикладному слою.

### Interfaces

Logger, QtLogBridge, LoggingSettings;

### Reuse / extension points

Писать через Logger, без второго backend или очереди для того же потока.

### Сохранённое описание и навигация

### Назначение и границы

Qt-free core владеет очередью и файловым backend. Модули отправляют записи
через `Logger`. Прикладной слой читает настройки через `LoggingSettings`
и перенаправляет сообщения Qt через `QtLogBridge`. Политика очереди и
завершение логгера описаны в спецификации.

### Переиспользование и проверки

- [Спецификация и результаты проверок](../../LOGGING.md).
- [API](../../../include/iqscope/logging), [реализация](../../../src/core/logging), [Qt bridge](../../../src/app/QtLogBridge.hpp), [настройки](../../../src/app/LoggingSettings.hpp).
- [Тесты ядра](../../../tests/unit/logging), [тесты интеграции с Qt](../../../tests/unit/app/QtLoggingTest.cpp).

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Политика логирования](../../LOGGING.md) |
| Source | [Logger.cpp](../../../src/core/logging/Logger.cpp) |
| Tests | [LogQueueTest.cpp](../../../tests/unit/logging/LogQueueTest.cpp) |
| Evidence | [Зафиксированные проверки](../../LOGGING.md#проверки) |
| ADR | [Логирование](../../adr/ADR-026-logging.md) |
