# GDI CI для IQScope

## Собрать образ на машине воркера

В образе `iqscope-ci:1` заранее устанавливаются APT-пакеты из
`scripts/apt-packages.txt` и закреплённая версия Lizard. Сборка образа использует
`ci/install_dependencies.sh`. Исходники приложения поступают из коммита во время
checkout. При изменении зависимостей соберите образ под новым тегом и обновите
сопоставление на воркере.

Из корня IQScope выполните:

```bash
docker build --pull=false -f ci/Dockerfile -t iqscope-ci:1 .
docker run --rm -v "$PWD:/workspace:ro" iqscope-ci:1 \
  bash /workspace/scripts/bootstrap.sh --check
```

Dockerfile закрепляет базу по digest. При необходимости передайте
`--build-arg BASE_IMAGE=...` с образом `act`, совместимым с текущим воркером.
Для сборки образа нужен доступ к APT и PyPI.

Если прокси доступен только на loopback хоста, используйте его через сеть
хоста и передайте переменные из текущего окружения:

```bash
docker build --network=host --pull=false \
  --build-arg HTTP_PROXY --build-arg HTTPS_PROXY \
  --build-arg http_proxy --build-arg https_proxy \
  -f ci/Dockerfile -t iqscope-ci:1 .
```

## Подключить образ к GDI

1. Убедитесь, что образ загружен в Docker Engine воркера. В
   `~/.config/gdi/worker.json` добавьте в существующий объект `platforms`
   сопоставление `"iqscope-ci": "iqscope-ci:1"`. Сохраните остальные платформы.
2. Проверьте, что `.github/workflows/ci.yml` выбирает `runs-on: iqscope-ci`.
   Workflow проекта выполняет checkout и запускает сборку:

   ```yaml
   runs-on: iqscope-ci
   steps:
     - uses: actions/checkout@v5
     - name: Build and test
       run: bash ci/run_local_ci.sh --full
   ```

3. Запустите воркер командой `gdi worker start` или перезапустите работающую
   службу через `gdi worker restart`. Воркер объявит новую конфигурацию и
   закрепит локальный ID образа. После смены образа отправляйте новый CI-запрос.
4. Опубликуйте коммит IQScope. Отправьте CI для полученного publication ID
   на воркер с платформой `iqscope-ci`:

   ```bash
   gdi ci submit drive --publication PUBLICATION_ID --worker WORKER_ID --profile full
   gdi worker job logs -n 50 --follow
   ```

В логе сначала должен пройти checkout, затем этап `environment` должен найти
инструменты и библиотеки в образе. Пакеты устанавливаются при сборке Docker-образа
один раз. Текущие исходники компилируются и тестируются в каждом прогоне.
