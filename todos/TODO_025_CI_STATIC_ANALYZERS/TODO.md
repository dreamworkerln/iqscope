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
