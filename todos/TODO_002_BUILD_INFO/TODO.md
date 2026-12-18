# BuildInfo: происхождение сборки

## Metadata

```json
{
  "id": "TODO_002",
  "title": "BuildInfo: происхождение сборки",
  "design": "ACCEPTED",
  "execution": "IMPLEMENTED",
  "verification": "PASS",
  "created": "2026-12-18",
  "updated": "2026-12-18",
  "architecture_coverage": {
    "impact": "CHANGE",
    "mechanisms": [
      {
        "id": "build-info",
        "action": "EXTEND"
      }
    ],
    "result": "PASS",
    "assessment": "#architecture-coverage"
  },
  "validation_gates": [
    {
      "id": "LOCAL_CI",
      "required": true,
      "result": "PASS",
      "evidence": "evidence/LOCAL.md"
    },
    {
      "id": "INCREMENTAL_PROVENANCE",
      "required": true,
      "result": "PASS",
      "evidence": "evidence/LOCAL.md"
    },
    {
      "id": "UBUNTU_RELEASE_SMOKE",
      "required": true,
      "result": "PASS",
      "evidence": "evidence/LOCAL.md"
    }
  ]
}
```

## Description

Реализовать BuildInfo по согласованному инкременту 11.28, переиспользуя Version.

## Scope

Расширить существующий Version по [контракту 11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md)
и сохранить iqscope::version(). Владелец согласовал scope и AC этого
инкремента. SystemInfo, About и Self Benchmark остаются вне задачи.

## Acceptance Criteria

- AC-01: совместимость version(); Qt-free BuildInfo без потребности в Git в runtime.
- AC-02: обычная сборка обновляет HEAD/dirty, а no-op не переписывает ответственный файл.
- AC-03: detached, исходники без Git и недоступные значения обозначены явно.
- AC-04: экспорт для Ubuntu 22.04 несёт SHA исходного git archive и проходит host smoke.
- AC-05: адресные проверки и локальный CI в iqscope-ci:2 проходят.

## Progress

Version расширен. Локальный CI, инкрементальная пересборка и запуск
экспортированного Release подтверждены. TODO остаётся IMPLEMENTED/PASS
до решения о закрытии.

## Result

[Проверки и точный кандидат](evidence/LOCAL.md).

## Architecture Coverage

CHANGE: расширяется существующий механизм build-info. L1 сохраняет ID,
L2 — прежнего владельца Qt-free core, L3 — контракт 11.28. CMake собирает
метаданные компиляции; приложение получает неизменяемые данные без Git
или новых runtime-зависимостей. Проверки Git fixtures, API и экспорта
относятся к этому scope.
