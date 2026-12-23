# Архив CI IQScope на образе iqscope-ci:2

GDI CI для IQScope отключён. Действующий способ проверки —
[локальный CI через Docker и act](../BUILD.md#ci). Здесь сохранены настройки
образа, профиля TSan и история удалённого запуска.

В старом локальном образе `iqscope-ci:2` с ID
`sha256:5cbbbfcc1d1a0ff6120acd2dbb8efd5e72274930e85cca84ac5e6c14ce4ce68b`
проверен Cppcheck 2.13.0. Это результат исторического прогона.

## Настройка окружения

### Собрать образ на машине воркера

В образе `iqscope-ci:2` заранее устанавливаются APT-пакеты из
`scripts/apt-packages.txt`, закреплённая версия Lizard и `libclang-rt-18-dev`
для ThreadSanitizer. Сетевой доступ к APT и PyPI нужен при сборке образа.
Во время CI инструменты и библиотеки уже доступны в контейнере. Исходники
поступают из проверяемого коммита при checkout.

При изменении зависимостей соберите образ под новым тегом. Обновите тег в
`platforms.iqscope-ci` на воркере и в `jobs.tsan.container.image` в workflow.

Из корня IQScope выполните:

```bash
docker build --pull=false -f ci/Dockerfile -t iqscope-ci:2 .
docker run --rm --pull=never --network=none -v "$PWD:/workspace:ro" iqscope-ci:2 \
  bash /workspace/scripts/bootstrap.sh --check
```

Dockerfile закрепляет базу по digest. При необходимости передайте
`--build-arg BASE_IMAGE=...` с образом `act`, совместимым с текущим воркером.

Если прокси доступен только на loopback хоста, используйте его через сеть
хоста и передайте переменные из текущего окружения:

```bash
docker build --network=host --pull=false \
  --build-arg HTTP_PROXY --build-arg HTTPS_PROXY \
  --build-arg http_proxy --build-arg https_proxy \
  -f ci/Dockerfile -t iqscope-ci:2 .
```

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
  iqscope-ci:2 setarch x86_64 -R /bin/true
```

Пересоздайте профиль из стандартного профиля при обновлении Docker. Файл читает
`act` на хосте при создании контейнера, до checkout. Профиль применяется только
к job `tsan`. Job `full` использует стандартный профиль Docker. Оба job обязательны.

## Подключить образ и профиль на каждом воркере

1. Используйте GDI с поддержкой `workflow_vars`. Образ `iqscope-ci:2` должен
   быть доступен в локальном Docker Engine каждого воркера.
2. Добавьте в `worker.json` сопоставление образа и путь к профилю, сохранив
   остальные настройки. Пример фрагмента конфигурации одного воркера:

   ```json
   {
     "platforms": {
       "iqscope-ci": "iqscope-ci:2"
     },
     "workflow_vars": {
       "IQSCOPE_TSAN_SECCOMP": "/etc/gdi/iqscope-tsan-seccomp.json"
     }
   }
   ```

   Укажите абсолютный путь к подготовленному профилю на этом хосте. На другом
   хосте путь может отличаться. Workflow читает `vars.IQSCOPE_TSAN_SECCOMP`.
3. Проверьте запуск контейнера с этим профилем командой `setarch` из раздела
   выше. Выполните `gdi worker check --runtime`, затем запустите службу
   через `gdi worker start` или перезапустите её через `gdi worker restart`.
   После изменения ревизии воркера отправляйте новый CI-запрос.

## Запустить GDI CI

Этот раздел сохраняет прежний способ отправки задания. GDI CI отключён,
поэтому команды ниже для IQScope не выполнять. Путь к профилю в прежнем
режиме брался из настроек воркера:

```bash
gdi ci submit drive --publication PUBLICATION_ID --worker WORKER_ID --profile full \
  --event workflow_dispatch
gdi worker job logs -n 50 --follow
```

В логе job `full` проверяет окружение, запускает обычные сборки, статический
анализ и ASan/UBSan. Затем job `tsan` использует preset с Clang и запускает
тесты под ThreadSanitizer. Проверьте, что оба job завершились успешно и GDI
опубликовал итоговый PASS.
