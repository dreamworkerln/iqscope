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

Статический анализ использует реальные compile commands. Lizard применяет
пороги ADR-050. Превышения разбираются вручную. Наличие инструментов для
всех этапов проверяется на обязательном этапе `environment`.

`.github/workflows/ci.yml` описывает задачу для GDI worker. После восстановления
опубликованного коммита на хосте `act` запускает job внутри контейнера;
`actions/checkout@v5` переносит исходники в контейнер. Затем отдельный шаг
`ci/install_dependencies.sh` устанавливает APT-пакеты из общего списка и
Lizard 1.17.31 в venv под `RUNNER_TEMP`; путь передаётся следующим шагам через
`GITHUB_PATH`. Скрипт предназначен для job-контейнера Debian/Ubuntu с root
или non-interactive sudo и доступом к APT/PyPI. Версия Lizard закреплена
для воспроизводимости базового анализа; версии APT определяет образ.
На хосте worker пакеты не устанавливаются. Если образ не поддерживает
установку или не предоставляет требуемые версии SDK (в частности CMake
>= 3.24), согласуется подготовленный администратором образ. Локальный
`bootstrap.sh --check` остаётся диагностикой, а не установкой. Публикация Git и CI — отдельные задания:
сначала подтверждение PUBLISHED, затем CI на конкретном publication ID.
Отчёт GDI проверяется отдельно; успешный push не означает успешный CI.

Первые реальные результаты GCC/Clang, CTest, инструментов качества, sanitizer
и повторной сборки фиксируются в PROGRESS.md после получения отчёта worker.
