# Обновление статического анализа CI и адаптация к Cppcheck 2.23.0

## Metadata

```json
{
  "id": "TODO_025",
  "title": "Обновление статического анализа CI и адаптация к Cppcheck 2.23.0",
  "design": "DRAFT",
  "execution": "OPEN",
  "verification": "NOT_RUN",
  "created": "2026-12-22",
  "updated": "2026-12-22",
  "architecture_coverage": {
    "impact": "UNASSESSED",
    "mechanisms": [],
    "result": "NOT_RUN"
  }
}
```

## Description

Исследовать и согласовать обновление анализаторов IQScope в CI, начиная с адаптации к Cppcheck 2.23.0. Сохранить воспроизводимые сравнения, разобрать изменившуюся диагностику и спланировать интеграцию согласованных версий.

## Предлагаемый объём

- Cppcheck — разобрать результаты перехода с 2.13.0 на 2.23.0.
  Проверить фактическую инициализацию диагностируемых объектов по путям
  создания и использования. Исправлять подтверждённые дефекты и отдельно
  документировать ложные срабатывания и спорные рекомендации.
- Инвентаризировать остальные проверки исходников в текущем CI, начиная
  с clang-tidy и Lizard. Для каждого инструмента выбрать и закрепить версию,
  проверить совместимость с используемыми компиляторами и параметрами,
  сравнить результаты на одном снимке и разобрать изменения диагностики.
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

## Образ для всех статических проверок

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
Второй запускает четыре штатных этапа на одном снимке рабочего дерева,
включая локальные правки. Сетевой доступ контейнеру при проверке отключён.
В напечатанном каталоге сохраняются версии, исходный HEAD, SHA-256 снимка,
журналы и коды всех четырёх этапов. Ненулевой код отдельного инструмента
фиксируется в отчёте, после чего запускается следующий инструмент.
Штатный запуск через `act` использует прежний тег `iqscope-ci:2`.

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
[StftTile.cpp](../../src/core/fft/StftTile.cpp:138) и
[IqWaveform.cpp](../../src/core/io/IqWaveform.cpp:54).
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

Открытые проверки перед заменой штатного образа — Debug и TSan
с компилятором Clang 23.1.8. Clang 18 пока нужен как контрольный
компилятор для воспроизведения. Для углубления расследования можно
свести LLVM IR к вычислению одного порога и определить, в каких
промежуточных версиях LLVM меняется результат. Новые подавления
Cppcheck и перевод штатного workflow на другой образ остаются
отдельными решениями.

## Тестовый образ Cppcheck 2.23.0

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
