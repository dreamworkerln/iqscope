# SystemInfo: окружение запуска IQScope

## Metadata

```json
{
  "id": "TODO_004",
  "title": "SystemInfo: окружение запуска IQScope",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [{"id": "system-info", "action": "EXTEND"}],
    "result": "NOT_RUN",
    "assessment": "#architecture-coverage"
  }
}
```

## Description

Подготовить снимок фактической среды выполнения для Self Benchmark по контракту 11.28.

## Scope

SystemInfo описывает фактическое окружение запущенного IQScope.
Benchmark сможет использовать снимок вместе с BuildInfo, который содержит
данные о сборке бинарника.
[SystemInfo в контракте 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md) ·
[Архитектурная карточка](../../docs/architecture/systems/PLANNED.md#l2-system-info).

Согласованный первый инкремент:

- ОС, дистрибутив и ядро, версия Qt в runtime и активный платформенный плагин.
- Модель CPU, физические и логические ядра, CPU, доступные процессу.
  Общая и доступная RAM, объём swap.
- Снимок для будущего потребителя Benchmark. Активный OpenGL renderer
  и накопитель тестового каталога подключаются отдельно, когда появятся
  соответствующий контекст и путь. Полный перечень полей задан в 11.28.

Согласованный интерфейс — Help → System Information… с разделами «ОС и Qt»,
«Процессор» и «Память». Разделы «Графика» и «Диск» добавляются вместе с
соответствующими источниками. Кнопка Copy копирует текст всей сводки.

## Acceptance Criteria

- AC-01: Снимок отражает параметры работающего приложения и ОС. Число
  доступных процессу CPU учитывает ограничения среды.
- AC-02: Отсутствующие значения явно представлены как N/A. Снимок не
  содержит hostname, имени пользователя, серийных номеров и других
  ненужных идентификаторов.
- AC-03: Сборщик можно вызвать отдельно от участка измерения Benchmark.
  Формат снимка позволяет потребителю различать известные и отсутствующие
  значения.
- AC-04: Help → System Information… открывает сводку. Copy копирует
  показанные сведения всех разделов одним текстом.

## Progress

Владелец согласовал размещение SystemInfo в отдельном диалоге меню Help
и копирование сводки, затем поручил реализацию без запуска тестов.
Сборщик и диалог реализованы. Результат проверки исполнения не заявлен.

## Architecture Coverage

Инкремент развивает зарегистрированный механизм system-info. [L1-карта](../../docs/architecture/SYSTEM_MAP.md#mechanisms)
ведёт к [L2-карточке](../../docs/architecture/systems/PLANNED.md#l2-system-info).
Раздел SystemInfo в [контракте 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md)
описывает необходимый снимок среды (L3). Сборщик готовит снимок отдельно
от диалога, чтобы его мог использовать будущий Benchmark.

L4: [сборщик](../../src/app/SystemInfo.cpp),
[диалог](../../src/app/SystemInfoDialog.cpp) и
[действие в Help](../../src/app/main.cpp).
