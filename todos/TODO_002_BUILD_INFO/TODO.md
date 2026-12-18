# BuildInfo: происхождение сборки

## Metadata

```json
{
  "id": "TODO_002",
  "title": "BuildInfo: происхождение сборки",
  "design": "ACCEPTED",
  "execution": "CLOSED",
  "verification": "PASS",
  "created": "2026-12-18",
  "updated": "2026-12-19",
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
  ],
  "related_adrs": [
    {
      "id": "ADR-027",
      "relation": "AFFECTED_BY",
      "scope": "Согласованный CMake/Ninja workflow, пресеты сборки и получение зависимостей ограничивают генерацию и экспорт BuildInfo."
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
экспортированного Release подтверждены. Задача закрыта по решению владельца.

## Result

2026-12-18 владелец принял BuildInfo и поручил закрыть TODO_002. Принята
проверенная ревизия `8181c7f19d6a221a67a36cf76039dda94f5f8b06`. AC-01–AC-05, три обязательных gate и
Architecture Coverage — PASS. [Проверки и ограничения](evidence/LOCAL.md).
Интерфейс Help → About, SystemInfo и Self Benchmark вне принятого scope.

## Architecture Coverage

2026-12-19 выполнена ретроспективная сверка по принятому
`8181c7f19d6a221a67a36cf76039dda94f5f8b06`. Влияние CHANGE ограничено
расширением существующего механизма `build-info`. Владелец Qt-free core
и API `iqscope::version()` сохранены. Новый механизм и runtime-зависимости
не добавлены.

| Направление | Что подтверждено на принятом снимке |
| --- | --- |
| L1 → L2 → L3 | [SYSTEM_MAP](../../docs/architecture/SYSTEM_MAP.md) сохраняет ID `build-info` и владельца. [Карточка](../../docs/architecture/systems/BUILD_INFO.md) ведёт к [11.28](../../docs/architecture/contracts/SELF_BENCHMARK.md) и [ADR-027](../../docs/adr/ADR-027-build.md). ADR-027 применим к сборочному маршруту и пресетам, а требования к содержанию BuildInfo заданы в 11.28. |
| L3 → L4 | [Version.hpp](../../include/iqscope/Version.hpp) объявляет `version()` и read-only `buildInfo()`. [Version.cpp](../../src/core/Version.cpp) возвращает встроенные данные. [CMakeLists](../../CMakeLists.txt) запускает [генератор](../../cmake/WriteBuildInfo.cmake) при сборке, связывает его с `iqscope_core` и передаёт конфигурацию, компилятор, архитектуру и версии зависимостей. Git нужен для сбора сведений при сборке и не вызывается из runtime. |
| L4 → L1–L3 | От API и CMake проверен путь до [скрипта Release](../../scripts/build_local_release.sh) и [Dockerfile](../../ci/Dockerfile.ubuntu-22.04-release). Скрипт берёт архив и SHA из одного коммита, а Dockerfile передаёт SHA и ветку генератору. Оба пути обслуживают `build-info`, сохраняя владельца и контракт. |
| Применимость проверок | [BuildSmoke](../../tests/unit/BuildSmokeTest.cpp) проверяет API и поля. [Git fixture](../../tests/cmake/BuildInfoGit.cmake) проверяет clean, dirty, detached, отсутствие Git и метаданные архива. Результаты CI, инкрементальной пересборки и smoke экспортированного Release зафиксированы для принятого SHA. |

Результат сверки по данному scope — PASS. Git diff подтвердил, что с принятого
снимка перечисленные исходники, генератор, тесты и путь Release не изменились.
Проверки не перезапускались. Позднейшее Help → About, текущий workflow CI
и следующий инкремент SystemInfo этой оценкой не покрываются. Исходная
приёмка и её evidence сохранены.

### Evidence

- [Сохранённые прогоны, точный target и ограничения](evidence/LOCAL.md).
