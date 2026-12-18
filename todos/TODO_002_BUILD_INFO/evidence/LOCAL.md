# BuildInfo — локальная проверка

Кандидат `8181c7f19d6a221a67a36cf76039dda94f5f8b06`, ветка dev. CI выполнялся через
`./scripts/run_full_ci_act.sh` в локальном образе `iqscope-ci:2`
(ID `sha256:5cbbbfcc1d1a0ff6120acd2dbb8efd5e72274930e85cca84ac5e6c14ce4ce68b`).

| Проверка | Фактический результат |
| --- | --- |
| AC-01, AC-03, AC-05: полный локальный CI | PASS. GCC и Clang по 171/171; ASan/UBSan и TSan по 143/143. Format, clang-tidy, Cppcheck и Lizard прошли. BuildSmoke.EmbeddedBuildInfo и BuildInfo.GitMetadata входят в прогоны. |
| AC-02: инкрементальная пересборка | PASS. В отдельной копии в CI-образе Ninja сохранил прежний заголовок и объект Version при no-op. Правка документа дала Dirty; коммит документа дал новый SHA и Clean в скомпилированном объекте. В обоих случаях configure не повторялся, несвязанный объект TimeCoordinates не переписан. |
| AC-04: экспорт и запуск | PASS. `./scripts/build_local_release.sh` собрал Ubuntu 22.04 x86-64 с BUILD_TESTING=OFF; проверенный бинарник содержит SHA кандидата и прошёл offscreen smoke на Linux Mint 21.1. SHA-256 бинарника `d3a679abd88296007ec961b236a52a59109af6e173258b1e05cf59a6948b6f5e`. |

Область соответствует BuildInfo по 11.28. Полный набор тестов в Ubuntu 22.04,
GDI CI, UI потребителей BuildInfo и benchmark вне этого прогона.
Не является решением о закрытии задачи.
