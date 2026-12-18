# Версия и происхождение сборки

## L2 build-info

- Design: Accepted
- Implementation: Implemented
- Verification: Not tested
- Scope: Поля происхождения сборки по инкременту BuildInfo в 11.28.

### Purpose and capabilities

Версия приложения и встроенные сведения о точных исходниках, сборке и зависимостях.

### Owner and boundaries

Qt-free core предоставляет версию. Потребители уже включают точку входа приложения. Runtime SystemInfo отдельно.

### Interfaces

`iqscope::version()` сохраняет прежний API. `iqscope::buildInfo()` возвращает
неизменяемую структуру с полями Git, UTC, компилятора, конфигурации,
архитектуры, Qt и FFTW, санитайзера и сборочных опций GUI/тестов.

### Reuse / extension points

About, benchmark и диагностические отчёты используют этот API по мере
реализации. CMake обновляет генерируемый заголовок при изменении входов,
состояния Git или конфигурации. Неизменившийся заголовок не переписывается.
Контейнерная сборка передаёт SHA и ветку архива явно; без проверяемой
информации Git поля получают unknown.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракт 11.28](../contracts/SELF_BENCHMARK.md) |
| Source | [Version.cpp](../../../src/core/Version.cpp) |
| Tests | [BuildInfo и version](../../../tests/unit/BuildSmokeTest.cpp) |
| Tests | [Git fixtures](../../../tests/cmake/BuildInfoGit.cmake) |
| Evidence | None: отдельная проверка BuildInfo по 11.28 ещё не выполнялась |
| ADR | [Сборка](../../adr/ADR-027-build.md) |
