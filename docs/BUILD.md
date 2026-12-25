# Сборка и локальная CI IQScope

## Требования

64-битный Linux, GCC или Clang с C++20, CMake >= 3.24, Ninja, pkg-config,
Qt >= 6.2 (Widgets, OpenGLWidgets), OpenGL/Mesa, FFTW3f. spdlog и GoogleTest
используются из установленных пакетов при наличии; иначе CMake может получить
зафиксированные версии v1.14.1 и v1.15.2 через FetchContent. Версии закреплены
тегами релизов, не контрольными суммами; для полностью offline-сборки установите
пакеты заранее либо предоставьте локальные исходники FetchContent. FFTW3f пока
требуется как системная библиотека (pkg-config `fftw3f`). CMake не запускает sudo.

На Debian/Ubuntu сначала выполните проверку:

```bash
./scripts/bootstrap.sh --check
```

Она только выводит найденные инструменты и модули pkg-config. Отсутствие
модуля в pkg-config требует дополнительной проверки SDK, если он установлен
нестандартно. Установка системных пакетов — только по явной команде оператора:

```bash
./scripts/bootstrap.sh --install
```

Lizard устанавливается отдельно в выбранное Python-окружение (например,
`pipx install lizard==1.17.31` при установленном pipx). Общий список APT
пакетов находится в `scripts/apt-packages.txt`. Локальный сценарий `run_local_ci.sh`
ничего не устанавливает.

## Сборка и запуск

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
./build/debug/iqscope
```

Предусмотрены presets `debug`, `release`, `profile`, `relwithdebinfo`, `gcc`, `clang`,
`asan-ubsan`, `tsan`. Санитайзеры выполняются раздельно, пока только для
Qt-free ядра и его тестов. Для сборки только ядра можно передать
`-DIQSCOPE_BUILD_GUI=OFF`; для запрета сетевой загрузки зависимостей —
`-DIQSCOPE_FETCH_DEPS=OFF`. У каждого preset собственный каталог `build/` и
`compile_commands.json`. Не переключайте компилятор в существующем build-dir.

### Режимы сборки Viewer

| Preset | Назначение | Встроенные профилировочные замеры |
| --- | --- | --- |
| `release` | Оптимизированная сборка для работы | Выключены при компиляции |
| `debug` | Отладка с символами и проверками | Выключены при компиляции |
| `relwithdebinfo` | Оптимизация с символами | Выключены при компиляции |
| `profile` | RelWithDebInfo с `IQSCOPE_ENABLE_PROFILING=ON` | Компилируются с `IQSCOPE_PROFILING=1` |

```bash
cmake --preset profile
cmake --build --preset profile --parallel "$(bash ci/parallel_jobs.sh)"
IQSCOPE_WHEEL_TRACE=1 ./build/profile/iqscope
```

CMake передаёт компилятору `-DIQSCOPE_PROFILING=1` через
`target_compile_definitions` при включённом `IQSCOPE_ENABLE_PROFILING`
в конфигурации RelWithDebInfo. Блоки `#ifdef IQSCOPE_PROFILING` исключают
фоновые замеры, буферы выборок и расчёт перцентилей планировщика и STFT
из Release и Debug.

В `profile` сразу измеряются ожидание и выполнение задач, задержка отмены
задач STFT, время до первого предварительного и первого точного тайла
спектрограммы, а также время растеризации. Переменная
`IQSCOPE_WHEEL_TRACE=1` дополнительно включает запись ввода и отрисовки
в `wheel-iqscope-*.log`. Замеры ожидания мьютекса бюджета требуют вызова
`setProfilingEnabled(true)` для конкретного бюджета. В остальных сборках
запрос игнорируется, `mutexWait` пуст. CMake ограничивает профилирование
конфигурацией RelWithDebInfo даже при повторном использовании каталога.
Отдельный флаг `IQSCOPE_X11_WHEEL=1` управляет обработкой ввода во всех
сборках с поддержкой XCB. Performance Monitor доступен во всех режимах.
Для источника Spectrogram вне `profile` вместо времени появления тайлов
отображается `Requires profile build`. Готовность точного тайла проверяется
отдельным флагом `exactTilePresented`, в том числе в smoke-тесте.

**Quick Benchmark** запускает собственные таймеры на время выбранных
сценариев во всех сборках. В Performance Monitor при выборе Quick Benchmark
время Exact и Sparse берётся из замеров самого бенчмарка. Для сравнения
производительности обычной программы запускайте его в `release`.
Счётчики задач, память, покрытие Sparse Preview и рабочие таймеры
планировщика и автоконтраста доступны во всех сборках.

Текущий каркас: минимальное Qt-окно, `iqscope_core`, проверка версии ядра,
линковки FFTW3f/spdlog и offscreen-запуск GUI. Это не готовый Viewer; тест
запуска не проверяет OpenGL-контекст, FFT или рендеринг. Qt Test и тесты GPU
добавляются при реализации соответствующих подсистем.

## Локальный Release для Ubuntu 22.04 x86_64

На Linux с доступом к Docker и локальным базовым образом `ubuntu:22.04`:

```bash
./scripts/build_local_release.sh
```

Закоммитьте входы сборки перед запуском. Docker получает только файлы сборки
из текущего HEAD. Компилятор, CMake и сборочные зависимости находятся в
Ubuntu 22.04. При первом запуске сборщику нужна сеть для APT, Python-пакета
CMake и закреплённой версии spdlog. Release собирается с `BUILD_TESTING=OFF`.
На хосте выполняется короткий offscreen smoke-тест готового бинарника со
временными пользовательскими каталогами. После его успеха бинарник доступен
в `build/ubuntu-22.04-release/iqscope`, архив — в
`build/iqscope-local-release.tar.gz`, лог — в `scripts/build_local_release.log`.
Для запуска бинарника на хосте нужны совместимые runtime-библиотеки Qt/OpenGL.
Полный набор тестов выполняется через отдельный workflow CI.
Порядок подготовки RC, приёмки и публикации описан в
[процессе выпуска версии](development/WORKFLOW_IQSCOPE.md#выпуск-версии).

## Отзывчивость осциллограммы

[Базовый замер I/Q Waveform и сравнение ревизий](history/WAVEFORM_RESPONSE_BASELINE.md).

## CI

Локальный CI выполняется через Docker и `act` со штатным workflow и локальным образом. Из корня репозитория:

```bash
./scripts/run_full_ci_act.sh quick
./scripts/run_full_ci_act.sh full
```

Запускателю нужны доступ к локальному Docker Engine и локальный образ
`iqscope-ci:3`. Для `full` также нужен читаемый профиль seccomp для TSan.
Сборка образа и настройка профиля описаны в [руководстве по CI](GDI_CI.md).
Системные
компиляторы и анализаторы хоста не используются.

| Профиль | Проверки | Лог |
| --- | --- | --- |
| `quick` | Environment, GCC и Clang с CTest, форматирование, Cppcheck и Lizard | `scripts/run_quick_ci_act.log` |
| `full` | Все этапы quick плюс clang-tidy, ASan/UBSan и TSan | `scripts/run_full_ci_act.log` |

`quick` подходит для промежуточного прогона. `full` запускайте перед приёмкой
инкремента или по отдельному заданию. Вызов без аргументов сохраняет `full`.
`ci/run_local_ci.sh` выполняет этапы внутри CI-образа. Сбой `format`
или `complexity` выводит
`WARNING` с кодом выхода, после чего выполняются следующие этапы. Сбой
любого другого этапа останавливает прогон. При отдельном запуске через
`--stage` код выхода проверки сохраняется.
Для файлов с нарушениями `format` выводит в лог unified diff с правками
`clang-format`. Сценарий оставляет исходные файлы в прежнем виде.

Сборка, CTest, clang-tidy, Cppcheck и Lizard используют число доступных
логических CPU по `nproc` минус два, минимум один worker.
То же правило применяется к сборке Ubuntu Release и компиляции Cppcheck
при сборке образа статанализа. [Расчёт числа jobs](../ci/parallel_jobs.sh).
Статический анализ использует реальные compile commands. Cppcheck загружает
поставляемую модель `--library=googletest` для корректного разбора тестовых
макросов. Cppcheck 2.23.0 применяет
[точечные подавления](../ci/cppcheck-suppressions.xml) по ID, пути и
хешу диагностики. Новая диагностика сохраняет блокирующий код выхода.
Lizard применяет
пороги ADR-050. Превышения разбираются вручную. Наличие инструментов для
всех этапов проверяется на обязательном этапе `environment`.

`.github/workflows/ci.yml` выбирает платформу `iqscope-ci`. Job `full` делает
checkout и вызывает `--quick` либо `--full --skip-tsan`. Для `full` отдельный
job `tsan` запускает `--stage tsan` с Clang и профилем seccomp. В образе уже есть APT-пакеты,
Lizard и runtime Clang TSan. Подготовка профиля и команда CI описаны
в [настройке окружения CI](GDI_CI.md#настройка-окружения).

Результаты локального прогона фиксируются в [PROGRESS](../PROGRESS.md)
и соответствующем TODO.
