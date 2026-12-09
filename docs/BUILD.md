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

Предусмотрены presets `debug`, `release`, `relwithdebinfo`, `gcc`, `clang`,
`asan-ubsan`, `tsan`. Санитайзеры выполняются раздельно, пока только для
Qt-free ядра и его тестов. Для сборки только ядра можно передать
`-DIQSCOPE_BUILD_GUI=OFF`; для запрета сетевой загрузки зависимостей —
`-DIQSCOPE_FETCH_DEPS=OFF`. У каждого preset собственный каталог `build/` и
`compile_commands.json`. Не переключайте компилятор в существующем build-dir.

Текущий каркас: минимальное Qt-окно, `iqscope_core`, проверка версии ядра,
линковки FFTW3f/spdlog и offscreen-запуск GUI. Это не готовый Viewer; тест
запуска не проверяет OpenGL-контекст, FFT или рендеринг. Qt Test и тесты GPU
добавляются при реализации соответствующих подсистем.

## CI

Подготовка образа с зависимостями и его подключение к воркеру описаны в
[руководстве по GDI CI](GDI_CI.md).

```bash
./ci/run_local_ci.sh --list-stages
./ci/run_local_ci.sh --stage environment
./ci/run_local_ci.sh --full
```

Этапы: environment, gcc, clang, format, tidy, cppcheck, complexity,
asan-ubsan, tsan. В полном прогоне сбой `format` или `complexity` выводит
`WARNING` с кодом выхода, после чего выполняются следующие этапы. Сбой
любого другого этапа останавливает прогон. При отдельном запуске через
`--stage` код выхода проверки сохраняется.
Для файлов с нарушениями `format` выводит в лог unified diff с правками
`clang-format`. Сценарий оставляет исходные файлы в прежнем виде.

Статический анализ использует реальные compile commands. Cppcheck загружает
поставляемую модель `--library=googletest` для корректного разбора тестовых
макросов; в `iqscope-ci:2` проверена версия 2.13.0. Lizard применяет
пороги ADR-050. Превышения разбираются вручную. Наличие инструментов для
всех этапов проверяется на обязательном этапе `environment`.

`.github/workflows/ci.yml` выбирает платформу `iqscope-ci`. Job `full` делает
checkout и вызывает `--full --skip-tsan`; обязательный job `tsan` запускает
`--stage tsan` с Clang и отдельным профилем seccomp. В образе уже есть APT-пакеты,
Lizard и runtime Clang TSan. Подготовка профиля и команда CI описаны
в [настройке окружения GDI CI](GDI_CI.md#настройка-окружения).

Первые реальные результаты GCC/Clang, CTest, инструментов качества, sanitizer
и повторной сборки фиксируются в PROGRESS.md после получения отчёта worker.
