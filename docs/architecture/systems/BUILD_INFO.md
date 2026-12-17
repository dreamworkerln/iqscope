# Версия и происхождение сборки

## L2 build-info

- Design: Accepted
- Implementation: Partial
- Verification: Not tested
- Scope: Доступ к версии сборки и запланированное расширение provenance в 11.28.

### Purpose and capabilities

Действующий Version доступен приложению; 11.28 определяет расширение до BuildInfo.

### Owner and boundaries

Qt-free core предоставляет версию. Потребители уже включают точку входа приложения. Runtime SystemInfo отдельно.

### Interfaces

iqscope::version(); согласованный контракт BuildInfo описывает будущую детализацию.

### Reuse / extension points

Расширять существующий Version по 11.28 и проверять потребителей приложения.

### Implementation scope

Есть базовая version() и smoke-тест. Расширенные build provenance поля 11.28 не реализованы.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракт 11.28](../contracts/SELF_BENCHMARK.md) |
| Source | [Version.cpp](../../../src/core/Version.cpp) |
| Tests | [CoreVersion smoke](../../../tests/unit/BuildSmokeTest.cpp) |
| Evidence | None: отдельная проверка BuildInfo по 11.28 ещё не выполнялась |
| ADR | [Сборка](../../adr/ADR-027-build.md) |
