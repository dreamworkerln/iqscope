# Образ локального CI IQScope

Штатный CI запускается через Docker и `act` на Linux x86_64.
GDI CI отключён. [Прежние инструкции и образ :2](history/GDI_CI_V2.md)
сохранены в архиве.

## Настройка окружения

### Собрать iqscope-ci:3

Из корня репозитория:

```bash
./scripts/build_static_analysis_image.sh --ci-v3
docker image inspect iqscope-ci:3 --format '{{.Id}}'
docker run --rm --pull=never --network=none \
    --mount "type=bind,source=$PWD,target=/workspace,readonly" \
    --entrypoint bash iqscope-ci:3 /workspace/scripts/bootstrap.sh --check
```

Скрипт сначала собирает локальную базу `iqscope-ci:base-v3` из
[ci/Dockerfile](../ci/Dockerfile), где базовый образ Ubuntu для `act`
закреплён по digest. [Следующий Dockerfile](../ci/Dockerfile.static-analysis)
устанавливает GCC/G++ и libstdc++ 14.2.0, Clang и compiler-rt 23.1.8,
clang-tidy и clang-format 23.1.8, Cppcheck 2.23.0 и Lizard 1.26.2.
Версия пакетов GCC закреплена в Dockerfile, целостность пакетов
проверяется APT по подписанному индексу. SHA-256 исходников Cppcheck,
[пакетов LLVM](../ci/static-analysis-clang-packages.txt) и
[Python-пакетов](../ci/static-analysis-requirements.txt) закреплены в
репозитории.

При сборке нужен доступ к Ubuntu APT, apt.llvm.org, GitHub и PyPI.
Скрипт берёт настройки прокси из окружения хоста: `http_proxy`,
`https_proxy`, `ftp_proxy`, `all_proxy`, `no_proxy` и их вариантов
в верхнем регистре. Если прокси слушает на loopback, Docker использует
сеть хоста на время сборки. При сетевом сбое первой загрузки скрипт
однократно пробует другой маршрут, если прокси настроен. Во время
проверок компиляторы и библиотеки уже находятся в образе.

### Выпустить следующий тег

Обновите закреплённые версии и контрольные суммы в рецепте и манифестах.
В скрипте сборки задайте новый тег и отдельный тег промежуточной базы.
Соберите образ и проверьте версии инструментов и идентификатор образа.
Сделайте новый тег доступным в Docker на каждом хосте, где запускается CI.

При переключении обновите образ платформы в
[локальном запускателе](../scripts/run_full_ci_act.sh) и образ отдельной
задачи TSan в [workflow](../.github/workflows/ci.yml). Проверьте
совместимость [списка Cppcheck](../ci/cppcheck-suppressions.xml) с выбранной
версией анализатора. Выполните `./scripts/run_full_ci_act.sh full` и
проверьте статус обеих задач. Для отката верните одним изменением прежние
теги и соответствующие правила Cppcheck, сохранив прежний образ локально.

### Подготовить профиль seccomp для TSan

На Linux с `vm.mmap_rnd_bits=32` Clang TSan при несовместимом размещении
памяти может перезапустить тест с ASLR, отключённым для его процесса.
Для этого ему нужен `personality(PER_LINUX | ADDR_NO_RANDOMIZE)`. Добавьте
в стандартный профиль seccomp установленной версии Docker одно правило
для этого аргумента (262144). Глобальный параметр ядра менять не требуется.

На хосте воркера (проверено с Docker Engine 29.9.0):

```bash
(
  set -euo pipefail
  docker_version=$(docker version --format '{{.Server.Version}}')
  profile_dir=$(mktemp -d)
  trap 'rm -rf "$profile_dir"' EXIT
  curl -fsSL "https://raw.githubusercontent.com/moby/moby/docker-v${docker_version}/vendor/github.com/moby/profiles/seccomp/default.json" \
    -o "$profile_dir/default.json"
  jq -e '.syscalls += [{
    "names": ["personality"],
    "action": "SCMP_ACT_ALLOW",
    "args": [{"index": 0, "value": 262144, "op": "SCMP_CMP_EQ"}]
  }]' "$profile_dir/default.json" > "$profile_dir/iqscope-tsan-seccomp.json"
  install -m 0644 "$profile_dir/iqscope-tsan-seccomp.json" \
    "$HOME/.config/gdi/iqscope-tsan-seccomp.json"
)

docker run --rm --pull=never --network=none \
  --security-opt "seccomp=$HOME/.config/gdi/iqscope-tsan-seccomp.json" \
  iqscope-ci:3 setarch x86_64 -R /bin/true
```

Пересоздайте профиль из стандартного профиля при обновлении Docker. Файл читает
`act` на хосте при создании контейнера, до checkout. Профиль применяется только
к job `tsan`. Job `full` использует стандартный профиль Docker. Оба job обязательны.

Запускатель по умолчанию берёт профиль из
`${XDG_CONFIG_HOME:-$HOME/.config}/gdi/iqscope-tsan-seccomp.json`.
Другой путь можно передать через `IQSCOPE_TSAN_SECCOMP`.
