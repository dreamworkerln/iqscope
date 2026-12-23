# Обновление статического анализа CI и адаптация к Cppcheck 2.23.0

## Metadata

```json
{
  "id": "TODO_025",
  "title": "Обновление статического анализа CI и адаптация к Cppcheck 2.23.0",
  "design": "ACCEPTED",
  "execution": "CLOSED",
  "verification": "PASS",
  "created": "2026-12-22",
  "updated": "2026-12-23",
  "architecture_coverage": {
    "impact": "NONE",
    "mechanisms": [
      {
        "id": "spectral",
        "action": "AFFECTED"
      },
      {
        "id": "fft-context-pool",
        "action": "AFFECTED"
      },
      {
        "id": "task-scheduler",
        "action": "AFFECTED"
      },
      {
        "id": "stft-prefetch-lod",
        "action": "AFFECTED"
      },
      {
        "id": "viewer-presentation",
        "action": "AFFECTED"
      }
    ],
    "result": "PASS",
    "assessment": "#architecture-coverage"
  },
  "validation_gates": [
    {
      "id": "TOOLCHAIN_COMPARISON",
      "required": true,
      "result": "PASS",
      "evidence": "#проверка-при-закрытии"
    },
    {
      "id": "CPPCHECK_SCOPE",
      "required": true,
      "result": "PASS",
      "evidence": "#точечные-подавления-cppcheck-на-кандидате"
    },
    {
      "id": "LOCAL_CI",
      "required": true,
      "result": "PASS",
      "evidence": "#повтор-штатного-ci"
    }
  ],
  "related_adrs": [
    {
      "id": "ADR-027",
      "relation": "AFFECTED_BY",
      "scope": "Рецепт CI сохраняет CMake/Ninja, общие presets и закрепление зависимостей."
    },
    {
      "id": "ADR-050",
      "relation": "AFFECTED_BY",
      "scope": "Миграция сохраняет набор штатных этапов и разделение задач full и tsan."
    }
  ]
}
```

## Description

Исследовать и согласовать обновление анализаторов IQScope в CI, начиная с адаптации к Cppcheck 2.23.0. Сохранить воспроизводимые сравнения, разобрать изменившуюся диагностику и спланировать интеграцию согласованных версий.

## Scope

- Cppcheck — разобрать результаты перехода с 2.13.0 на 2.23.0.
  Проверить фактическую инициализацию диагностируемых объектов по путям
  создания и использования. Исправлять подтверждённые дефекты и отдельно
  документировать ложные срабатывания и спорные рекомендации.
- Инвентаризировать остальные проверки исходников в текущем CI, начиная
  с clang-tidy и Lizard. Для каждого инструмента выбрать и закрепить версию,
  проверить совместимость с используемыми компиляторами и параметрами,
  сравнить результаты на одном снимке и разобрать изменения диагностики.
- Проверить обновление компиляторов GCC и Clang, заголовков и runtime
  libstdc++, а также compiler-rt для санитайзеров. Сравнить сборки на
  одной ревизии с сохранением базы и SDK CI.
- Подготовить интеграцию согласованных версий в новый тег CI-образа.
  Согласовать параметры, критерии прохождения и точечные исключения до
  переключения штатного CI. Проверить воспроизводимость сборки образа и
  отдельных этапов, обновить инструкции запуска и описать возврат к
  предыдущему тегу.
- Первый этап ограничен экспериментальным образом. Переход штатного
  pipeline на новый образ остаётся отдельным решением по итогам адаптации.

Начальные точки — [инструкция сборки CI-образа](../../docs/GDI_CI.md),
[локальный CI](../../docs/BUILD.md#ci) и
[штатные этапы](../../ci/run_local_ci.sh).

## Acceptance Criteria

- AC-01: сравнить Cppcheck 2.13.0 и 2.23.0 на одном снимке, разобрать
  изменившиеся диагностики и подтвердить область согласованных исключений.
- AC-02: сравнить GCC, Clang, clang-format, clang-tidy и Lizard на общей
  ревизии с совместимым SDK. Закрепить версии и входы сборки нового образа.
- AC-03: подключить согласованный список Cppcheck к штатному этапу и
  провести полный локальный CI на `:3`, включая отдельный TSan.
- AC-04: проверить штатный рецепт сборки и описать создание следующего
  образа, запуск, сохранение прежнего образа и откат.

## Кандидат стабильного CI-тулчейна

Для эксперимента использовался образ `iqscope-ci:toolchain-test`
на фоне прежнего `iqscope-ci:2`. Актуальный рецепт и порядок штатного
запуска описаны в [руководстве по CI](../../docs/GDI_CI.md).

Проверяем переход вместе с обновлением анализаторов. База кандидата —
Ubuntu 24.04 LTS и SDK существующего `iqscope-ci:analysis`. Сборка
дистрибутивного бинарника под Ubuntu 22.04 имеет собственный
[Dockerfile](../../ci/Dockerfile.ubuntu-22.04-release).

| Инструмент | Штатный `iqscope-ci:2` | Кандидат |
| --- | --- | --- |
| GCC / G++ | 13.3.0 | 14.2.0, пакет Noble `14.2.0-4ubuntu2~24.04.2` |
| Заголовки и runtime libstdc++ | заголовки GCC 13, runtime 14.2.0 | заголовки и runtime 14.2.0, тот же пакетный релиз Noble |
| Clang / compiler-rt | 18.1.3 | 23.1.8, LLVM `8bd1f7f0e771` |
| clang-tidy / clang-format | 18.1.3 | 23.1.8 |
| Cppcheck | 2.13.0 | 2.23.0 |
| Lizard | 1.17.31 | 1.26.2 |
| CMake / Ninja | 3.28.3 / 1.11.1 | 3.28.3 / 1.11.1 |

Clang 23.1.8 — [официальный стабильный выпуск LLVM](https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.8)
с подписанным тегом. Префикс `8bd1f7f0e771` в имени закреплённых
пакетов совпадает с коммитом релиза. GCC 14.2.0 выбран как штатный
[пакет Ubuntu 24.04](https://packages.ubuntu.com/noble/amd64/g%2B%2B-14)
с обновлением из Noble Security и совпадающими версиями заголовков и
библиотеки. Clang в проверочном образе выбирает установку GCC 14.
Cppcheck закреплён по [релизу 2.23.0](https://github.com/cppcheck-opensource/cppcheck/releases/tag/2.23.0),
Lizard — по [пакету 1.26.2 на PyPI](https://pypi.org/project/lizard/1.26.2/).

Отдельный [Dockerfile кандидата](experiments/Dockerfile.toolchain-candidate)
добавляет закреплённые пакеты GCC 14 к `iqscope-ci:analysis`. Для
повторения на другом хосте сначала собрать этот базовый образ по разделу
выше. Затем из корня репозитория:

```bash
docker build --pull=false --network=host \
    --build-arg HTTP_PROXY --build-arg HTTPS_PROXY \
    --build-arg http_proxy --build-arg https_proxy \
    --build-arg NO_PROXY --build-arg no_proxy \
    -t iqscope-ci:toolchain-test \
    -f todos/TODO_025_CI_STATIC_ANALYZERS/experiments/Dockerfile.toolchain-candidate \
    todos/TODO_025_CI_STATIC_ANALYZERS/experiments
```

Команда рассчитана на хост с локальным прокси. Для прямого доступа
достаточно стандартной сети Docker и запуска без аргументов прокси.
Перед штатным переключением закрепить пакетные версии, версию и digest
базы и сохранить digest реально проверенного образа, чтобы воркеры
использовали одинаковый тулчейн. Критерии диагностики согласовать отдельно.

### Проверка кандидата

Проверен чистый снимок `08a257321c7f295b9f5d047a0f090afe24188ff0`
(SHA-256 архива
`68cbf6b6d7c6dc7c1c98c5913d5428dedf1307654386c355577bcc31563756cd`)
в локальном образе `iqscope-ci:toolchain-test` с ID
`sha256:6dc5a7f74c6ea1988884555b7a724e7ac972b19f22df6347bf2fb70045ad4904`.
Этапы запускались отдельно с 26 workers. TSan использовал утверждённый
локальный профиль seccomp. Обе Debug-сборки прошли
`StftLod.RetainsLevelNearScaleBoundary` и offscreen `Viewer.Startup`.

| Этап | Результат |
| --- | --- |
| GCC 14.2.0 Debug | 199/199 тестов |
| Clang 23.1.8 Debug | 199/199 тестов |
| GCC 14.2.0 ASan/UBSan | 159/159 тестов |
| Clang 23.1.8 TSan | 159/159 тестов |
| clang-tidy 23.1.8 | Два блокирующих замечания в тестах |
| Cppcheck 2.23.0, база GCC 14 | 65 диагностик, код выхода 1 |
| clang-format 23.1.8 | 19 файлов с расхождениями |
| Lizard 1.26.2 | 55 превышений порогов на 906 функциях |

clang-tidy повторил `bugprone-easily-swappable-parameters` для двух
имён виджетов в `checkTimePlotWheel` и
`bugprone-random-generator-seed` для фиксированного seed численного
теста. Cppcheck сохранил предыдущую разбивку: 55
`uninitMemberVarNoCtor`, шесть `useStlAlgorithm`, четыре
`passedByValue`. Настройки анализаторов при проверке сохранены.
Два замечания clang-tidy и политика обработки Cppcheck остаются
частью адаптации перед переключением workflow.

### Полный профиль на кандидате

Локальный запуск через `act` от 2026-12-23, журнал `ci-toolchain-full`.
Проверен `dev` на HEAD `08a257321c7f295b9f5d047a0f090afe24188ff0`
с локальными изменениями TODO_025 и скрипта сборки образа. SHA-256
снимка `6ef0e872ae8a1504b30d3fa5e6b7c3ba42c9c623580595e02a7df1868af3e89c`.
Временная копия workflow направляла обе задачи в проверенный выше
`iqscope-ci:toolchain-test` и использовала 26 параллельных заданий.

Профиль `full` завершился с кодом 1 (этап `tidy`, код 123).
GCC и Clang прошли по 198 тестов, включая offscreen `Viewer.Startup`
и регрессию LOD. По одному тесту прав доступа пропущено при запуске
контейнера от root. clang-format сообщил расхождения в 19 файлах.
clang-tidy повторил оба блокирующих замечания из предыдущего прогона.

Оставшиеся этапы запущены отдельно в том же образе. Cppcheck вернул 1
с 65 диагностиками. Lizard вернул 1 с 55 превышениями порогов на
906 функциях (неблокирующий этап). ASan/UBSan и TSan с локальным
профилем seccomp прошли по 159 тестов. Копия workflow и полные журналы
сохранены в `iqscope-toolchain-full-ci.zip`.

### Повтор clang-tidy после исправлений

Проверен только этап `tidy` на `iqscope-ci:toolchain-test` с clang-tidy
23.1.8 и 26 параллельными заданиями. Снимок рабочего дерева `dev`,
HEAD `08a257321c7f295b9f5d047a0f090afe24188ff0`, SHA-256 архива
`b1586b1546fd2c79a786a7f7e9b008c78e14792f053f47a60c100d4bb3e4d2bf`. Код выхода 0.

`checkTimePlotWheel` принимает типизированные виджеты вместо двух имён.
Для фиксированного seed в PSD-тесте согласовано исключение на одной
строке для `bugprone-random-generator-seed`. Оно сохраняет прежнюю
воспроизводимую последовательность семплов. Журнал — `iqscope-clang-tidy.log`.

### Повтор Cppcheck после разбора блокирующих диагностик

Этап Cppcheck 2.23.0 на `iqscope-ci:toolchain-test` проверил 95 файлов
на обоих снимках рабочего дерева `dev` (HEAD `08a257321c7f295b9f5d047a0f090afe24188ff0`). SHA-256
снимка после правок `7b6f0c5d22ee55cd9f6990eb31253497b52bdf95f862202277f522bfb0f7434d`. Оба прогона
вернули 1. Состав остатка и полный вывод сохранены в
`iqscope-cppcheck-followup.zip`.

| Диагностика | До | После |
| --- | ---: | ---: |
| `uninitMemberVarNoCtor` | 55 | 48 |
| `useStlAlgorithm` | 6 | 6 |
| `passedByValue` | 4 | 3 |

Поля лимитов, шаг STFT и число потоков получили безопасные значения
по умолчанию. Пустые результаты выдачи FFT-контекста и постановки
задачи имеют статус `Invalid`. Чтение охвата LOD принимает существующий
объект по константной ссылке. Прошли 29 целевых тестов GCC и отдельный
этап clang-tidy 23.1.8. Профиль `full` в этом прогоне не использовался.

Оставшиеся 48 сообщений указывают на объявления агрегатов. В
проверенных путях поля передаются при создании: метаданные сборки
генерируются с явными значениями, ключи тайлов строятся с заполненными
полями, планировщик получает готовый `TaskRequest`, а узел кэша создаётся
с ключом. Дефект чтения неинициализированного поля не подтверждён.
Шесть циклов добавляют строки в отчёты через `QString::operator+=`.
Замена их на `std::accumulate` не даёт установленного преимущества.
Три рекомендации о передаче по ссылке относятся к небольшим
структурам, которые вызывающие стороны создают прямо в вызове.
Настройки и подавления Cppcheck не изменялись.

### Точечные подавления Cppcheck на кандидате

Для Cppcheck 2.23.0 согласован [список из 57 исключений](../../ci/cppcheck-suppressions.xml).
Каждая запись задаёт ID, путь и диагностический хеш Cppcheck.
В эксперименте список подключал [отдельный запускатор](experiments/run-cppcheck-candidate.sh).
После перехода на `:3` XML применяется штатным этапом `cppcheck`.

Из корня репозитория можно передать снимок рабочего дерева в контейнер:

```bash
set -o pipefail
git ls-files -z --cached --others --exclude-standard |
    tar --null -cf - -T - |
    docker run --rm -i --pull=never --network=none --entrypoint bash \
        iqscope-ci:toolchain-test -c '
        set -euo pipefail
        mkdir /tmp/iqscope
        tar -xf - -C /tmp/iqscope
        cd /tmp/iqscope
        exec bash todos/TODO_025_CI_STATIC_ANALYZERS/experiments/run-cppcheck-candidate.sh
    '
```

Проверен рабочий снимок `dev` на HEAD `08a257321c7f295b9f5d047a0f090afe24188ff0`,
SHA-256 архива `de1b475582d44f617c5c79e2f532e85d56a26558348db8ceb1a0f876defc170f`, в образе кандидата, указанном выше.
Cppcheck проверил 95 файлов и вернул 0. В одноразовой копии сдвиг строк
в `StftTile.hpp` сохранил действие старых исключений, а новое поле
в `StftTileSettings` вызвало ровно одно предупреждение с тем же ID
`uninitMemberVarNoCtor` и кодом выхода 1.
Журналы и исходный XML с 57 диагностиками — в
`iqscope-cppcheck-suppressions.zip`.

### Полный CI с точечными подавлениями

На рабочем снимке `dev`, HEAD `08a257321c7f295b9f5d047a0f090afe24188ff0`,
SHA-256 архива `678b618d157322d64edddc7bc3270c6980a5fc48dbccbdfdf0673ea57d593679`,
полный workflow `act` в `iqscope-ci:toolchain-test` вернул 0. Локальная
копия workflow подключала согласованный список подавлений Cppcheck
с SHA-256 `d59d3b9beee7184a4a70616080d439042abdc85779a22848f1225cedadc9c475`
и запускала TSan отдельной задачей с локальным профилем seccomp.

GCC и Clang прошли по 198 тестов, включая offscreen `Viewer.Startup`
и регрессию LOD. По одному тесту прав доступа пропущено под root.
clang-tidy и Cppcheck прошли. ASan/UBSan и TSan прошли по 159 тестов.
Неблокирующие проверки нашли расхождения форматирования в 20
файлах и 55 превышений порогов Lizard на 906 функциях.
Журнал и временная копия workflow в `iqscope-toolchain-full-with-suppressions.zip`.

### Штатный CI на iqscope-ci:3

Образ собран командой `./scripts/build_static_analysis_image.sh --ci-v3`.
Локальный ID образа `sha256:5f9321be18e813d051b2bcb66e240d4ea43a9d2b0ecd6a25df08b8dc8e0088a4`.
Проверен рабочий снимок `dev` на HEAD `08a257321c7f295b9f5d047a0f090afe24188ff0`,
SHA-256 архива `ff95a01ff40d2a4748117af1feba70f09e0ae9370d796210a15a234700c6eea8`.

Штатный `./scripts/run_full_ci_act.sh full` вернул 0. Задачи `full` и
`tsan` прошли на `iqscope-ci:3`. Cppcheck использовал
[перенесённый список из 57 подавлений](../../ci/cppcheck-suppressions.xml)
с прежним SHA-256. Журналы сборки, версии и результаты обеих задач
сохранены в `iqscope-ci-3-full.zip`.
clang-format и Lizard остались неблокирующими (соответственно 20 файлов
и 55 превышений порогов на 906 функциях).

## Экспериментальный образ для всех статических проверок

Отдельный образ `iqscope-ci:analysis` сохраняет SDK и GCC из
`iqscope-ci:2` и добавляет Clang, compiler-rt, clang-tidy и clang-format
23.1.8, Cppcheck 2.23.0 и Lizard 1.26.2. Версии и контрольные суммы
закреплены в [Dockerfile](../../ci/Dockerfile.static-analysis),
[пакетах Clang](../../ci/static-analysis-clang-packages.txt) и
[зависимостях анализаторов](../../ci/static-analysis-requirements.txt).
Пакеты LLVM закреплены для Linux x86_64.

Из корня репозитория:

```bash
./scripts/build_static_analysis_image.sh
./scripts/run_static_analysis.sh
```

Первый скрипт собирает образ на основе локального `iqscope-ci:2`.
Настройки скрипт берёт из экспортированных переменных
`http_proxy`, `https_proxy`, `ftp_proxy`, `all_proxy` и `no_proxy`
и их вариантов в верхнем регистре. Для локального адреса прокси скрипт
выбирает сеть хоста на время сборки. При наличии прокси скрипт начинает
с последнего маршрута, на котором успешно собрался образ
(`build/analysis-network-route`). Для первой сборки используется прокси.
При сетевом сбое первого скачивания допускается одна смена маршрута в
любую сторону. Остальные скачивания и сборка идут по выбранному маршруту.
Ошибки HTTP и аутентификации завершают запуск. Если переменные прокси
отсутствуют, используется прямое подключение.
Второй запускает четыре штатных этапа на одном снимке рабочего дерева,
включая локальные правки. Сетевой доступ контейнеру при проверке отключён.
В напечатанном каталоге сохраняются версии, исходный HEAD, SHA-256 снимка,
журналы и коды всех четырёх этапов. Ненулевой код отдельного инструмента
фиксируется в отчёте, после чего запускается следующий инструмент.
Во время эксперимента штатный запуск через `act` использовал `iqscope-ci:2`.

### Первый прогон всего статанализа

Локальный прогон на исходниках `903bc7a3af118c0fcc8b97e0966ede5215ce2612`.
SHA-256 снимка рабочего дерева
`eeeb2f4fbecb223ca828ed4b67649981258662065e1eb73a148c7c5fe87193ad`.
Контейнер видел восемь логических CPU, лимит составил шесть процессов.

| Этап | Результат |
| --- | --- |
| clang-format 23.1.8 | 19 файлов с расхождениями |
| clang-tidy 23.1.8 | 84 уникальные диагностики по позиции и правилу, в том числе 65 `portability-avoid-pragma-once` и 15 `bugprone-signed-bitwise`. Ошибок компиляции не найдено |
| Cppcheck 2.23.0 | 87 диагностик, в том числе 55 `uninitMemberVarNoCtor` |
| Lizard 1.26.2 | 55 функций превысили текущие пороги |

Логи этого прогона на хосте находятся в `/tmp/iqscope-static-analysis.swQO1V`.
Все четыре этапа завершились с замечаниями. Настройки анализаторов и пороги
взяты из штатного CI.

### Разбор диагностик

Адресный прогон clang-tidy на восьми затронутых файлах прошёл после
уточнения типов операндов сдвига и объединения двух условий удержания
кадра Spectrogram. По первому полному отчёту отдельно остаются замечания
к двум параметрам одного типа в smoke-тесте и фиксированному seed
в воспроизводимом DSP-тесте.

Целевой набор исключений Cppcheck сократил отчёт с 87 до 77 диагностик.
Уточнение имён параметров и согласование объявлений с определениями
убрали ещё 12. Остались 55 `uninitMemberVarNoCtor`, шесть
`useStlAlgorithm` и четыре `passedByValue`. У `BuildInfo`,
`StftTileKey` и `WaveformPoint` значения передаются при создании
экземпляров. Их инициализация видна в
[BuildInfoGenerated.hpp.in](../../cmake/BuildInfoGenerated.hpp.in),
[StftTile.cpp](../../src/core/fft/StftTile.cpp#L138) и
[IqWaveform.cpp](../../src/core/io/IqWaveform.cpp#L54).
Для оставшихся групп новые исключения не вводились.

При проверке исходного `HEAD` `3f728c5` Clang 18.1.3 с `-O1` и
`-O3` вернул LOD 2 на вызове `chooseStftLod(79, 10, 3)`, где тест
ожидает 3. Clang с `-O0` и GCC 13.3.0 с `-O0`, `-O1` и
`-O3` вернули 3. Исходники выбора LOD и соответствующее утверждение
теста совпадают с `HEAD`.

Адресный clang-tidy после переименований прошёл на шести файлах.
На GCC 13.3.0 с `-O1` прошли 49 из 49 целевых тестов,
включая LOD, координаты, импорт GQRX и offscreen Viewer.Startup.

Локальные журналы находятся в каталогах
`/tmp/iqscope-static-analysis.ZQ6lXL`,
`/tmp/iqscope-static-followup.8fXcBw` и
`/tmp/iqscope-static-names.gBxPUp`.

### Release на Clang 23.1.8 и проверка LOD

В `iqscope-ci:analysis` собран Release на Clang 23.1.8. Прошли все
199 тестов CTest, в том числе `StftLod.RetainsLevelNearScaleBoundary`
и offscreen `Viewer.Startup`. Отдельная программа связалась с
ASan/UBSan из compiler-rt 23.1.8 и успешно запустилась. Полный CI
не запускался. Логи сборки и CTest на хосте находятся в
`/tmp/iqscope-clang23-release.w48Wgn`.

На чистом `3f728c5` Clang 18.1.3 с `-O1` воспроизвёл LOD 2 на
`chooseStftLod(79, 10, 3)` отдельно под ASan, UBSan и под обоими вместе.
Санитайзеры не выдали диагностик. При генерации машинного кода
из одного и того же LLVM IR получили LOD 2 и `FE_INVALID=1` на Clang 18,
LOD 3 и `FE_INVALID=0` на Clang 23. В машинном коде Clang 18
масштабирование порога `0.9L * 8` обнуляет явный целый бит
нормализованного 80-битного числа x87. Clang 23 выполняет умножение
в x87 и сохраняет ожидаемый уровень. Исходники выбора LOD не менялись.
IR, ассемблер и журналы проверки находятся в
`/tmp/iqscope-clang23-lod.XPba4P`.

### Повторение на другом хосте

Из корня репозитория при наличии локального `iqscope-ci:2`:

```bash
./scripts/build_static_analysis_image.sh
./todos/TODO_025_CI_STATIC_ANALYZERS/experiments/reproduce-clang-lod.sh
```

Проверка использует архив коммита `3f728c5`, Clang 18 из базового образа
и Clang 23.1.8 из нового образа. В отчёт входят результаты для
`-O0`, `-O1`, `-O3`, общий прогон ASan/UBSan, IR и ассемблер
при `-O1`. Последний блок подаёт одну функцию из IR Clang 18 обоим
генераторам машинного кода с отключёнными повторными LLVM IR passes.
Сценарий запускается на x86_64 и работает с синтетическим входом.

| Компилятор | `-O0` | `-O1` | `-O3` |
| --- | --- | --- | --- |
| Clang 18.1.3 | LOD 3 | LOD 2 | LOD 2 |
| Clang 23.1.8 | LOD 3 | LOD 3 | LOD 3 |

В IR Clang 18 пороги по-прежнему вычисляются через `fmul x86_fp80`.
Разница появляется при преобразовании IR в машинный код x86_64.
Для порога `0.9L × 8` код Clang 18 меняет биты мантиссы и показателя
целочисленными инструкциями. При входном LOD 3 явный целый бит x87
сбрасывается при ненулевом показателе, поэтому сравнение даёт
`FE_INVALID` и выбирается запасная ветка через `log2l`.
Clang 23 оставляет умножение x87 и возвращает LOD 3 из ветки гистерезиса.

### Проверка на принимающем хосте

2026-12-23, Linux x86_64, ядро 6.8.0-110, Docker 29.9.0.
Пробник из архива `3f728c58076b265c98b412703bd69e91bbd9493d`
повторил все результаты таблицы. У Clang 18.1.3 при `-O1` и `-O3`
получены LOD 2 и `FE_INVALID=1`, а с ASan/UBSan при `-O1` —
тот же результат без диагностик санитайзеров. Clang 23.1.8 вернул
LOD 3 с `FE_INVALID=0` при всех трёх уровнях оптимизации.

Из одного извлечённого IR Clang 18 при отключённых повторных LLVM
passes получены LOD 2 и `FE_INVALID=1` для backend Clang 18,
LOD 3 и `FE_INVALID=0` для backend Clang 23. В исходном IR есть
`fmul x86_fp80`. В ассемблере backend 18 пороги строятся через
`shlq`, `addq` и `adcq` над представлением x87, а backend 23
сохраняет `fmul` и `fmulp`.

Отдельные прогоны на `08a257321c7f295b9f5d047a0f090afe24188ff0`,
в образе `iqscope-ci:analysis` с Clang 23.1.8
(`sha256:776dcd854ed27829df85cb850d6c52406af83f0c69a4922b8fe9c26a0a287476`).
Сборка и тесты использовали 26 потоков, на два меньше числа доступных CPU.

| Проверка | Результат |
| --- | --- |
| Debug, preset `clang` | 199/199, включая `StftLod.RetainsLevelNearScaleBoundary` и offscreen `Viewer.Startup` |
| ThreadSanitizer, preset `tsan` | 159/159, без диагностик TSan, с профилем seccomp из инструкции |

Из-за сбоя DNS внутри Docker Python-пакеты скачаны отдельно на хосте
и установлены в образ офлайн по закреплённым версиям и SHA-256 из
`ci/static-analysis-requirements.txt`. Остальные входные данные
сборки взяты из штатного рецепта экспериментального образа.
Журналы, IR и ассемблер сохранены локально в
`/tmp/iqscope-handoff-checks.0uuy8P`.

### Минимальный IR и граница исправления LLVM

Сокращённый [LLVM IR](experiments/x87-scale.ll) выполняет
`0.9L * (long double)(1ULL << level)`. Отдельный
[пробник C](experiments/x87-scale-probe.c) передаёт `level=3` и проверяет
точное значение, `FE_INVALID` и явный целый бит x87.
Для запуска с установленным `llc` и C-компилятором из корня репозитория:

```bash
source_dir=todos/TODO_025_CI_STATIC_ANALYZERS/experiments
run_dir=$(mktemp -d /tmp/iqscope-x87.XXXXXX)
llc -O1 -relocation-model=pic -filetype=obj "$source_dir/x87-scale.ll" -o "$run_dir/scale.o"
cc -O0 "$source_dir/x87-scale-probe.c" "$run_dir/scale.o" -lm -o "$run_dir/probe"
"$run_dir/probe"
```

Ожидаемый вывод — `expected=1 FE_INVALID=0 integer_bit=1`. Пробник
возвращает 1 при неправильном результате. Пакеты LLVM 19–22 взяты из
подписанных репозиториев apt.llvm.org для Ubuntu Noble и распакованы
в рабочий каталог. Для минимального IR результат в каждой строке
одинаков при `-O0`, `-O1` и `-O3`. Полный LOD ниже проверен из одного
IR Clang 18 с backend-оптимизацией `-O1`.

| Backend | Минимальный IR | Целый бит x87 | Полный LOD | `FE_INVALID` |
| --- | --- | ---: | ---: | ---: |
| 18.1.3 | `40006666666666666666` | 0 | 2 | 1 |
| 19.1.7 | `40006666666666666666` | 0 | 2 | 1 |
| 20.1.8 | `4001e666666666666666` | 1 | 3 | 0 |
| 21.1.8 | `4001e666666666666666` | 1 | 3 | 0 |
| 22.1.8 | `4001e666666666666666` | 1 | 3 | 0 |
| 23.1.8 | `4001e666666666666666` | 1 | 3 | 0 |

LLVM исправил этот класс ошибок в
[#128618](https://github.com/llvm/llvm-project/pull/128618), закрывающем
[#128528](https://github.com/llvm/llvm-project/issues/128528).
`DAGCombiner::combineFMulOrFDivWithIntPow2` теперь исключает форматы
с явным целым битом, включая x87. Исправление `44d1dbd24c20` перенесено
в ветку 20.x как [`c99be9188631`](https://github.com/llvm/llvm-project/commit/c99be9188631e5f5a21a0041d85385bd05659a3d).
Перенос указан уже в [LLVM 20.1.0-rc3](https://discourse.llvm.org/t/llvm-20-1-0-rc3/84845);
защита подтверждена в исходниках тега `llvmorg-20.1.0`, а бинарный
прогон выполнен на 20.1.8. Для минимального IR при `-O0` не добавлялся
атрибут `optnone`, поэтому его результаты на старом backend отличаются
от компиляции полного C++ при `-O0).

Clang 18 остаётся контрольным компилятором для воспроизведения.
Решения по диагностике Cppcheck и перевод штатного workflow на другой
образ остаются отдельными.

## Тестовый образ Cppcheck 2.23.0

Раздел описывает историческое сравнение версий на штатном этапе до
перехода на `:3`. Для повторения сравнения используйте
[этап Cppcheck из Git-ревизии до переключения](../../docs/history/GDI_CI_V2.md).

Из корня IQScope подготовить временный контекст. Экспериментальный
[Dockerfile](experiments/Dockerfile.cppcheck-2.23.0) использует
`iqscope-ci:2` как базовый образ, собирает CLI из исходников и устанавливает
его вместе с файлами конфигурации в `/opt/cppcheck-2.23.0`.

```bash
set -euo pipefail
cppcheck_context=$(mktemp -d /tmp/iqscope-cppcheck-2.23.0.XXXXXX)
cp todos/TODO_025_CI_STATIC_ANALYZERS/experiments/Dockerfile.cppcheck-2.23.0 \
    "$cppcheck_context/Dockerfile"
curl -fL https://codeload.github.com/cppcheck-opensource/cppcheck/tar.gz/refs/tags/2.23.0 \
    -o "$cppcheck_context/cppcheck-2.23.0.tar.gz"
(
    cd "$cppcheck_context"
    printf '%s  %s\n' \
        ea25fe22db2b8570f8a08b38ffd1d669ef08428a84e64a22089e5a9c5a1d17b6 \
        cppcheck-2.23.0.tar.gz | sha256sum -c -
)
cpus=$(nproc)
jobs=$((cpus > 2 ? cpus - 2 : 1))
docker build --pull=false --network=none \
    --build-arg "CPPCHECK_BUILD_JOBS=$jobs" \
    -t iqscope-ci:cppcheck-2.23.0-test "$cppcheck_context"
docker run --rm --pull=never --network=none --entrypoint cppcheck \
    iqscope-ci:cppcheck-2.23.0-test --version
```

Ожидаемая версия `Cppcheck 2.23.0`.
[Официальный выпуск](https://github.com/cppcheck-opensource/cppcheck/releases/tag/2.23.0) ·
[Проверочный SHA-256 архива](https://fossies.org/linux/misc/cppcheck-2.23.0.tar.gz/index_o.html).

## Отдельный запуск Cppcheck

Создать один снимок текущего рабочего дерева. В снимок попадают
отслеживаемые файлы в рабочей версии и новые неигнорируемые файлы.
Каждый образ запускает штатный этап `cppcheck` в новом контейнере и
создаёт свои `compile_commands.json` и кэш с нуля. Запускать из корня
репозитория, когда снимок исходников стабилен.

```bash
set -euo pipefail
cppcheck_run=$(mktemp -d /tmp/iqscope-cppcheck-compare.XXXXXX)
snapshot="$cppcheck_run/iqscope-snapshot.tar"
git ls-files -z --cached --others --exclude-standard |
    tar --null -cf "$snapshot" -T -
sha256sum "$snapshot"

for image in iqscope-ci:2 iqscope-ci:cppcheck-2.23.0-test; do
    tag=${image#*:}
    if docker run --rm --pull=never --network=none \
        -v "$snapshot:/input.tar:ro" --entrypoint bash "$image" -c '
        set -eu
        mkdir /tmp/iqsource
        tar -C /tmp/iqsource -xf /input.tar
        cd /tmp/iqsource
        cppcheck --version
        bash ci/run_local_ci.sh --stage cppcheck
    ' >"$cppcheck_run/$tag.log" 2>&1; then
        code=0
    else
        code=$?
    fi
    printf '%s\n' "$code" > "$cppcheck_run/$tag.exit"
done
printf 'Отчёты в %s\n' "$cppcheck_run"
```

Для запуска только новой версии оставить в списке образов
`iqscope-ci:cppcheck-2.23.0-test`.

## Результаты сравнения

Оба прогона завершили анализ 95 файлов на одном снимке `dev`.
Сводка и список диагностик по файлам и строкам сохранены в
[результатах эксперимента](evidence/CPPCHECK_2_23_COMPARISON.md).

| Версия | Замечания | Код выхода |
| --- | ---: | ---: |
| 2.13.0 | 28 | 1 |
| 2.23.0 | 87 | 1 |

У новой версии 14 прежних замечаний исчезли, 14 сохранились и 73 появились.
Из 11 сообщений `knownConditionTrueFalse` в GUI-тестах исчезли три.
55 новых сообщений имеют ID `uninitMemberVarNoCtor`. Прежде чем менять
поля структур, нужно проверить, возможна ли фактически неинициализированная
память в поддерживаемых путях их создания и использования.

## Проверка при закрытии

На архиве коммита `08a257321c7f295b9f5d047a0f090afe24188ff0` сравнили прежний и новый тулчейн с одинаковыми
исходниками, скриптом этапов, Qt 6.4.2 и FFTW 3.3.10. Идентификаторы
образов `:2` и `:3` соответственно `sha256:f0eb93b86e2ecf975d5a7f5db63066bfe08df17deaf7a4f81bb273813e316249` и `sha256:5f9321be18e813d051b2bcb66e240d4ea43a9d2b0ecd6a25df08b8dc8e0088a4`.
Список подавлений из штатного `:3` в этом сравнении не участвует.

| Этап | `:2` | `:3` | Различия |
| --- | --- | --- | --- |
| GCC Debug | 198 прошли, 0 упали, 1 пропущено | 198 прошли, 0 упали, 1 пропущено | Одинаковые исходники и preset |
| Clang Debug | 198 прошли, 0 упали, 1 пропущено | 198 прошли, 0 упали, 1 пропущено | Одинаковые исходники и preset |
| clang-format | 17 файлов | 19 файлов | добавлено 2, исчезло 0 |
| clang-tidy | 1 диагностик | 2 диагностик | добавлено 1, исчезло 0 |
| Lizard | 55 функций | 55 функций | добавлено 0, исчезло 0 |

В clang-format 23.1.8 добавились расхождения в двух файлах: пробел
в объявлении указателя на член в `PerformanceMonitorDock.cpp` и пробел
перед инициализатором в `RawIqFile.cpp`. По Lizard набор функций
с превышениями совпал.

clang-tidy 18.1.3: `bugprone-easily-swappable-parameters` (1). clang-tidy 23.1.8:
`bugprone-easily-swappable-parameters` (1), `bugprone-random-generator-seed` (1). Здесь указаны уникальные диагностики проектного кода
по позиции и ID. Это сравнение до адаптации. Блокирующие замечания
по принятой ревизии проверены штатным CI ниже.
Разбор смены Cppcheck и проверка области подавлений приведены выше.
clang-format и Lizard продолжают выдавать неблокирующие замечания.

### Повтор штатного CI

На чистом коммите `e2c9563467ac7843257d48279d50752e218c45cb` локальный
`./scripts/run_full_ci_act.sh full` вернул 0.
CI использовал 26 параллельных заданий при 28 доступных логических CPU.
GCC и Clang прошли по 198 тестов, включая `Viewer.Startup` и регрессию LOD.
По одному тесту прав доступа пропущено в контейнерах с root.
clang-tidy и Cppcheck прошли, ASan/UBSan и отдельная задача TSan
с локальным профилем seccomp прошли по 159 тестов. clang-format сообщил
расхождения в 20 файлах, Lizard — 55 превышений порогов.
Проверочный список Cppcheck содержит 57 записей `id + fileName + hash`,
SHA-256 `d59d3b9beee7184a4a70616080d439042abdc85779a22848f1225cedadc9c475`.
Полный журнал и сравнительные отчёты сохранены в
`iqscope-todo-025-closure.zip`.

## Architecture Coverage

Target — `e2c9563467ac7843257d48279d50752e218c45cb`. Замена CI-образа,
toolchain и точечные исключения относятся к инфраструктуре проверки.
В затронутых runtime-механизмах инициализация переводит пустые запросы
и результаты в существующие недопустимые состояния, чтение охвата LOD
использует ссылку, проверки Viewer и DSP сохраняют назначение.
Границы L1–L3, контракты, владение и планирование существующих спектральных
компонентов, FFT-пула, планировщика и Viewer сохраняются. Новый runtime-механизм
не введён. На L4 подтверждён штатный CI на принятой ревизии, включая offscreen
и санитайзеры. Описание инструментария, сборки и отката актуализировано в
[BUILD](../../docs/BUILD.md#ci) и [руководстве по CI](../../docs/GDI_CI.md).
Результат — PASS для объёма TODO_025.

### Evidence

[Сравнение тулчейнов](#проверка-при-закрытии) ·
[Повтор штатного CI](#повтор-штатного-ci) ·
[Контроль подавлений](#точечные-подавления-cppcheck-на-кандидате).

## Result

2026-12-23 владелец поручил закрыть TODO_025 после проверки.
Принята ревизия `e2c9563467ac7843257d48279d50752e218c45cb`. AC-01–AC-04,
три обязательных gate и Architecture Coverage прошли.
Штатный образ `:3` собран и проверен. [Рецепт и откат](../../docs/GDI_CI.md).
