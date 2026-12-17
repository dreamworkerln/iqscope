# Логирование (ADR-026)

- Design: Accepted
- Implementation: Implemented
- Verification: Partial

Первый инкремент: Qt-free `LogFilter` и `LogQueue` в `src/core/logging`.
Типы категорий/уровней — `include/iqscope/logging/LogTypes.hpp`.
Очередь — внутренний компонент явно владеющего `Logger`, не Singleton.
Файловый backend и начальная интеграция с Qt реализованы.

## Политика очереди

- Единственный consumer, несколько producer. Ёмкость 1..16384 записей,
  выделение всех slots в конструкторе. Payload не более 1024 байт; обрезка
  отмечается флагом и счётчиком. Сохраняются время и thread id producer,
  категория, уровень. Payload копируется; очередь не владеет чужим view.
- `tryPush` не ожидает mutex, места, consumer или I/O. Контенция и переполнение
  учитываются как drops по уровню; это не hard real-time гарантия CPU latency.
  Последняя четверть слотов резервируется для INFO/WARN. При исчерпании
  резервов или контенции INFO/WARN также могут теряться: конечная память и
  отсутствие ожидания не позволяют гарантировать их сохранность. Не скрывать
  потери; backend периодически сообщает счётчики.
- ERROR/CRITICAL не занимают slots; результат `Bypass` передаётся отдельному синхронному пути `Logger`. Сам `LogQueue` не выполняет
  аварийную запись.
  OFF и неизвестные значения не допускаются в очередь.
- Глобальный INFO и независимые категорийные overrides, наследование при
  сбросе override; atomic thresholds. Потребитель сначала проверяет enabled,
  чтобы не форматировать отключённый TRACE. Фильтры меняются на лету.
- `popFor` ожидает только на consumer, выдаёт owning record по значению.
  `stop` атомарно закрывает очередь, отбрасывает pending records с учётом
  числа, будит consumer. Повторный stop безопасен. После stop обычные новые
  записи отвергаются; счётчик drops не включает намеренные отказы при stop.
  Владение очередью должно переживать все producer/consumer calls.

## Файловый backend и lifetime

- `Logger` — явно владеющий Qt-free сервис, pimpl скрывает spdlog. Один
  consumer на экземпляр; отдельный `spdlog::sinks::rotating_file_sink_mt`
  на `iqscope.log`, 10 MiB и пять архивов. Один владелец каталога логов;
  одновременная ротация нескольких процессов в одном каталоге не поддерживается.
- Путь выбирается по абсолютному XDG_STATE_HOME, затем абсолютному HOME
  (`.local/state/iqscope/logs`); явный путь из `LogConfig` имеет приоритет.
  При отсутствии доступного пути или ошибке открытия — fallback в stderr,
  без остановки приложения. Настраиваемое дублирование в stderr.
- Сохраняются timestamp producer и хеш `std::thread::id` producer (не Linux TID),
  уровень, категория и payload. Форматирование sink выполняется на consumer
  для обычных сообщений; `enabled` позволяет избежать формирования отключённых
  сообщений. Ограничение payload 1024 байта, суффикс `[truncated]` в записи.
- ERROR/CRITICAL обходят очередь и синхронно пишут в sink с немедленным flush;
  при ошибке — stderr. Обрезка длинного аварийного сообщения учитывается отдельно.
  Фильтры применяются и к этим уровням; аварийный путь действует после requestStop.
  Это не signal-safe и не отдельный диск: аварийный вызов может ждать mutex sink
  и I/O. Не обещать сохранение при отказе диска, stderr или kill процесса;
  flush не означает fsync. Ошибка отложенного flush не позволяет восстановить
  уже переданные в буфер sink записи.
- Счётчики наблюдаемых ошибок file/stderr, открытия и обрезки доступны через
  `stats()`. Consumer каждые ~1 s сообщает изменившиеся суммарные потери очереди
  и выполняет flush файла; финальный отчёт/flush при остановке. Служебные
  отчёты не проходят через producer queue и не вызывают рекурсивное логирование.
- `requestStop` закрывает очередь без drain; destructor ожидает завершения
  consumer (включая уже начатый I/O). Все producer обязаны завершить обращения
  перед уничтожением Logger. Стратегия ограниченного времени выхода процесса
  по ADR-005 остаётся задачей интеграции; thread не отсоединяется.

## Qt bridge и настройки

- `main` владеет Logger, затем QtLogBridge, затем QApplication и окном;
  обратный порядок разрушения сохраняет Logger до снятия обработчика Qt.
  Qt требует process-wide callback без userdata: adapter содержит только
  защищённую невладеющую ссылку. Другие компоненты не используют её как
  глобальный сервис. Повторная установка отвергается, прежний handler
  восстанавливается. Shared mutex защищает lifetime при вызовах с workers;
  снятие обработчика ждёт уже начатые вызовы, включая аварийный I/O.
- Qt Debug/Info/Warning/Critical/Fatal соответствуют DEBUG/INFO/WARN/ERROR/
  CRITICAL категории ui; исходная Qt category добавляется в сообщение.
  Фильтр проверяется до UTF-8 преобразования. Исключения не выходят из
  callback; аварийная диагностика в stderr. Qt Fatal сохраняет штатное
  завершение Qt; фильтры Logger продолжают действовать.
- QSettings (организация и приложение IQScope): `logging/directory`
  (абсолютный путь или default), `logging/mirrorToStderr` (false),
  `logging/level` (info), `logging/categories/<category>` (inherit).
  Уровни: trace/debug/info/warn/error/critical/off. Неверный уровень
  заменяется default/inherit с предупреждением. Относительный путь
  заменяется default. `applyLogLevels` можно повторно вызвать на живом
  Logger; UI настроек и смена каталога без перезапуска не реализованы.
- Не обещать bounded shutdown при блокирующем I/O: общий процессный
  механизм ADR-005 и измерения остаются задачей интеграции scheduler.

## Следующий инкремент

Проверить Qt bridge и настройки в GDI CI, затем Coordinates. Замеры overhead,
shutdown и пользовательские настройки остаются открытыми задачами.

## Проверки

Восемь GoogleTest: уровни/override, резерв и bypass, владение и обрезка,
кольцевая адресация, stop/discard, wake consumer, лимиты ёмкости и
конкурентный учёт принятых/потерянных/отброшенных сообщений.
Локальный standalone smoke GCC и Clang с -Werror, ASan/UBSan — PASS;
по 100 конкурентных прогонов (2000 попыток записи каждый) на сборку.
GoogleTest, TSan, Cppcheck, clang-tidy, clang-format и Lizard — предстоит CI.

Файловый backend: шесть новых GoogleTest (синхронный critical после stop,
normal record и метаданные producer, отказ открытия независимо от UID,
ошибка записи/flush через /dev/full, bounded payload, ротация и пять архивов).
Повторный standalone queue/record smoke GCC/Clang -Werror и ASan/UBSan — PASS
(100 итераций). Реальная сборка Logger.cpp и GoogleTest ещё не выполнены:
CMake configure остановился на отсутствии FFTW3f; spdlog и GTest также
отсутствуют, DNS загрузки закреплённого spdlog недоступен. Требуется полный CI.

Backend CI `140dc62b` на `5705ad4a` — PASS. Новые Qt GoogleTest и сборка
интеграции требуют CI; локально Qt6/FFTW3f/spdlog отсутствуют.
