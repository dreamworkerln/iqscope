# Логирование и интеграция с Qt

- Design: Accepted
- Implementation: Implemented
- Verification: Partial
- Scope: базовый логгер, ограниченная очередь, файловый backend, Qt bridge и настройки.

## Назначение и границы

Qt-free core владеет очередью и файловым backend. Модули отправляют записи
через `Logger`. Прикладной слой читает настройки через `LoggingSettings`
и перенаправляет сообщения Qt через `QtLogBridge`. Политика очереди и
завершение логгера описаны в спецификации.

## Переиспользование и проверки

- [Спецификация и результаты проверок](../../LOGGING.md).
- [API](../../../include/iqscope/logging), [реализация](../../../src/core/logging), [Qt bridge](../../../src/app/QtLogBridge.hpp), [настройки](../../../src/app/LoggingSettings.hpp).
- [Тесты ядра](../../../tests/unit/logging), [тесты интеграции с Qt](../../../tests/unit/app/QtLoggingTest.cpp).
