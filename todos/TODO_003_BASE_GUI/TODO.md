# Базовый GUI IQScope

## Metadata

```json
{
  "id": "TODO_003",
  "title": "Базовый GUI IQScope",
  "design": "DRAFT",
  "execution": "OPEN",
  "verification": "NOT_RUN",
  "created": "2026-12-19",
  "updated": "2026-12-19",
  "architecture_coverage": {
    "impact": "UNASSESSED",
    "mechanisms": [],
    "result": "NOT_RUN"
  },
  "related_adrs": [
    {
      "id": "ADR-048",
      "relation": "AFFECTED_BY",
      "scope": "Встроенная панель Performance Monitor и неблокирующее обновление показателей."
    }
  ]
}
```

## Description

Подготовить базовый Qt-интерфейс IQScope: главное окно, меню и место для отображения текущей производительности.


## Scope

- Переиспользовать существующее главное окно Qt и меню Help → About IQScope.
- Предлагаемое размещение Performance Monitor — панель в главном окне,
  которую можно открыть и скрыть через View → Performance Monitor.
  Панель отображает доступные текущие показатели, например FPS, время кадра,
  FFT/s и пропускную способность IQ, согласно [ADR-048](../../docs/adr/ADR-048-performance.md).
- Сбор новых метрик, SystemInfo, компоновка приборов Viewer и реализация
  Self Benchmark оформляются отдельно. Help → Benchmark предусмотрен
  [контрактом 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md)
  как отдельное действие для запуска измерений и просмотра результатов.

## Acceptance Criteria

- AC-01. Главное окно открывается, меню доступно. Help → About IQScope
  показывает BuildInfo текущего бинарника, включая Git SHA там, где он известен.
- AC-02. Панель Performance Monitor можно открыть и скрыть из меню.
  Обновление доступных показателей сохраняет отзывчивость главного окна.
- AC-03. Панель отображает значения из доступных источников. Для недоступных
  показателей явно указано их состояние, включая сборку без источников метрик.

## Progress

По заданию владельца Help → About IQScope реализован в
`24375986dbe05b921b6afd1a4dcae0b68a65c3dc`. Release собрали в контейнере
Ubuntu 22.04. При offscreen smoke на хосте открыли About из меню, нашли
диалог и сверили Git SHA с BuildInfo.
[Запись проверки](../../PROGRESS.md#active-work).
