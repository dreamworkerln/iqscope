# Согласованное развитие IQScope

- Design: Accepted
- Implementation: Planned
- Verification: Not tested

Записи представляют согласованные области работ. Границы, отмеченные как открытые, нужно детализировать по существующим контрактам до реализации.

## L2 system-info

- Design: Accepted
- Implementation: Partial
- Verification: Not tested
- Scope: Runtime сведения об окружении сборочных диагностик и Benchmark.

### Purpose and capabilities

Runtime сведения об окружении сборочных диагностик и Benchmark.

### Owner and boundaries

Снимать сведения о системе отдельно от compile-time BuildInfo.

### Interfaces

Типизированный снимок SystemInfo собирается вне GUI. Help → System Information…
открывает текущую сводку и позволяет скопировать её целиком.

### Reuse / extension points

Будущий Benchmark может использовать снимок отдельно от диалога и
измеряемого участка. BuildInfo остаётся источником данных сборки.

### Implementation scope

Доступны сведения об ОС и Qt, топологии CPU, CPU affinity, RAM и swap.
Часть полей контракта, в том числе графический контекст, диск и сбор
данных во время Benchmark, будет подключена в следующих инкрементах.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракт 11.28](../contracts/SELF_BENCHMARK.md) |
| Source | [Сборщик SystemInfo](../../../src/app/SystemInfo.cpp) |
| Source | [Диалог System Information](../../../src/app/SystemInfoDialog.cpp) |
| Tests | None: отдельные тесты этого компонента ещё не добавлены |
| Evidence | None: отдельная проверка этого scope ещё не выполнялась |
| ADR | N/A: согласование содержится в контракте 11.28 |

## L2 self-benchmark

- Design: Accepted
- Implementation: Partial
- Verification: Not tested
- Scope: Пользовательские измерения с точным происхождением сборки и окружения.

### Purpose and capabilities

Пользовательские измерения с точным происхождением сборки и окружения.

### Owner and boundaries

Оркестрация измерений и создание отчёта. Вычислительные модули сохраняют собственных владельцев.

### Interfaces

Help → Benchmark, профили и отчёт согласно 11.28.

### Reuse / extension points

Использовать BuildInfo и SystemInfo, вызывать реальные реализации измеряемых модулей.

### Implementation scope

Help → Benchmark… выполняет в Quick reserve/release, конкуренцию
ResourceBudget и FFT/STFT в фоне с прогрессом и отменой. Сохраняет JSON,
HTML, краткий журнал и ZIP рядом с каталогом запуска. FFT измеряется
отдельно от подготовки входа, STFT включает чтение синтетического ЛЧМ
и полный расчёт блока. Scheduled STFT Tiles измеряет сквозной путь
через Scheduler, FFT-пул и кэш. STFT Deduplication сравнивает заявки
от 1, 8 и 32 потребителей. STFT Prefetch & LOD измеряет заполнение
кэша соседями и сравнивает покрытие Exact и Sparse. Конкуренция сравнивает 1, 2 и 4 потока на
одном бюджете. Quick также измеряет acquire/publish/eviction кэша,
mmap и декодирование IQ во временном файле с прогретым кэшем ОС,
а также задержку обмена с Qt event loop. Профили Standard / Extended
ожидают реализации.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракт 11.28](../contracts/SELF_BENCHMARK.md) |
| Source | [Диалог Benchmark](../../../src/app/BenchmarkDialog.cpp) |
| Source | [BenchmarkRunner](../../../src/app/BenchmarkRunner.cpp) |
| Source | [Сценарии FFT/STFT](../../../src/app/BenchmarkSpectral.cpp) |
| Source | [Cache, IQ I/O и Qt event loop](../../../src/app/BenchmarkCore.cpp) |
| Source | [Конкуренция ResourceBudget](../../../src/app/BenchmarkContention.cpp) |
| Source | [Локальный отчёт](../../../src/app/BenchmarkReport.cpp) |
| Tests | None: отдельные тесты этого компонента ещё не добавлены |
| Evidence | None: отдельная проверка этого scope ещё не выполнялась |
| ADR | [Профилирование](../../adr/ADR-048-performance.md) |

## L2 typed-cache

- Design: Accepted
- Implementation: Partial
- Verification: Not tested
- Scope: Типизированные записи, поиск, вытеснение, pinning и lease.

### Purpose and capabilities

Типизированные записи, поиск, вытеснение, pinning и lease.

### Owner and boundaries

Кэш владеет записями и сообщает о miss; запуск вычислений относится к scheduler.

### Interfaces

TypedCache<Key, Value>, CachePayload<Value> и CacheLease<Value>. Поиск возвращает неизменяемый lease, публикация принимает заранее полученный резерв.

### Reuse / extension points

Резервы проводить через ResourceBudget; расчёты FFT/STFT переиспользовать отдельно.

### Implementation scope

Кэш использует общий ResourceBudget и отдельный лимит активных и retired
результатов. При успешной публикации владелец передаёт полезные данные и
их исходный резерв. Резерв должен учитывать фактическую ёмкость payload
и применимую оценку метаданных. Повторный ключ отклоняется, замена проверяет
lease текущей версии. Инвалидация исключает старую версию из поиска,
сохраняя действующие lease. LRU пропускает закреплённые элементы.
Вытеснение убирает владение под mutex и уничтожает payload после его
освобождения. Поверх TypedCache работает StftTileCache. Источник задаёт
монотонную ревизию, неизменную при append-only. Полный тайл сохраняет
ключ и свою геометрию, а хвост публикуется новой неизменяемой версией.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Типизированный кэш и Scheduler](../contracts/CACHE_SCHEDULER.md) |
| Source | [TypedCache](../../../include/iqscope/cache/TypedCache.hpp) |
| Source | [CacheLease](../../../include/iqscope/cache/CacheLease.hpp) |
| Source | [STFT-тайлы](../../../src/core/fft/StftTile.cpp) |
| Tests | [Ревизии тайлов](../../../tests/unit/fft/StftTileSchedulingTest.cpp) |
| Tests | [Инварианты кэша](../../../tests/unit/cache/TypedCacheTest.cpp) |
| Evidence | None: отдельная проверка этого scope ещё не выполнялась |
| ADR | [Вытеснение](../../adr/ADR-014-cache-eviction.md) |

## L2 task-scheduler

- Design: Accepted
- Implementation: Partial
- Verification: Not tested
- Scope: Приоритеты, отмена и планирование фоновых вычислений.

### Purpose and capabilities

Приоритеты, отмена и планирование фоновых вычислений.

### Owner and boundaries

Планировщик управляет работой и приоритетами, но не владеет записями кэша.

### Interfaces

Очереди, приоритеты, отмена и замена устаревшей работы по Q1–Q9.

### Reuse / extension points

Использовать существующие Qt-free вычисления и учтённые резервы.

### Implementation scope

Отдельный Qt-пул с ограниченным числом активных заданий. Координатор
вне GUI проверяет резервы, выбирает задания по весам и приоритетам,
обходит заблокированные запросы и обрабатывает отмену. Внешнее
освобождение ресурсов сообщается через notifyResourcesChanged;
освобождение ресурсов завершившихся работ пробуждает очередь само.
Путь STFT отдаёт результат в Typed Cache. Дедупликация и подписки
используют завершение и смену приоритета ожидающей задачи.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Типизированный кэш и Scheduler](../contracts/CACHE_SCHEDULER.md) |
| Source | [TaskScheduler](../../../src/app/TaskScheduler.cpp) |
| Source | [STFT pipeline](../../../src/app/StftTilePipeline.cpp) |
| Tests | [Допуск Scheduler](../../../tests/unit/app/TaskSchedulerTest.cpp) |
| Evidence | None: отдельная проверка этого scope ещё не выполнялась |
| ADR | [Scheduler](../../adr/ADR-019-scheduler.md) |

## L2 inflight-registry

- Design: Accepted
- Implementation: Partial
- Verification: Not tested
- Scope: Физические задачи STFT, объединение запросов и актуальность подписок.

### Purpose and capabilities

Один активный расчёт тайла на физический ключ, независимые подписки и
ограниченный преемник для нового спроса или более длинного хвоста.

### Owner and boundaries

Реестр в STFT pipeline управляет интересом потребителя. Scheduler владеет
очередью, физической отменой и ресурсным допуском.

### Interfaces

StftConsumer задаёт текущее поколение. StftRequestHandle отменяет подписку,
сообщает готовность и запрашивает CacheLease с проверкой поколения.

### Reuse / extension points

Использует завершение TaskScheduler и StftTileCache. GUI может доставить
уведомление в свой поток и повторно проверить handle перед применением.

### Implementation scope

Работают объединение расчётов, независимая отмена, преемник после stop,
изменение приоритета, границы подписок и отмена старых ревизий. Выдача
готовности использует future; оконная доставка и ограничение очереди
GUI-событий добавляются вместе с потребителями Viewer.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Подписки и дедупликация](../contracts/CACHE_SCHEDULER.md#8-дедупликация-независимые-подписки-отмена-и-stale-results-вариант-c) |
| Source | [STFT InFlightRegistry](../../../src/app/StftTilePipeline.cpp) |
| Tests | [Независимая отмена и поколение](../../../tests/unit/app/StftInFlightTest.cpp) |
| Evidence | None: проверка исполнения не проводилась |
| ADR | [Scheduler](../../adr/ADR-019-scheduler.md) |

## L2 fft-context-pool

- Design: Accepted
- Implementation: Implemented
- Verification: Not tested
- Scope: Управление повторным использованием контекстов и workspace.

### Purpose and capabilities

Управление повторным использованием контекстов и workspace.

### Owner and boundaries

Пул управляет контекстами, не запускает прикладную работу.

### Interfaces

Контракт пула и ресурсных резервов в Cache/Scheduler.

### Reuse / extension points

Переиспользовать FftContext и MemoryReservation.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Ресурсный контракт](../contracts/CACHE_SCHEDULER.md) |
| Source | [FftContextPool](../../../src/core/fft/FftContextPool.cpp) |
| Tests | [Lease и изменение лимита пула](../../../tests/unit/fft/StftTileSchedulingTest.cpp) |
| Evidence | None: отдельная проверка этого scope ещё не выполнялась |
| ADR | [FFTW contexts](../../adr/ADR-020-fftw-contexts.md) |

## L2 viewer-presentation

Эксперимент 3D Spectrogram: общий viewport и тайлы STFT, отдельная камера OpenGL.

- Design: Accepted
- Implementation: Partial
- Verification: Partial
- Scope: Тайловый спектр, waveform/LOD, viewport и измерения первой очереди.

### Purpose and capabilities

Тайловый спектр, waveform/LOD, viewport и измерения первой очереди.

### Owner and boundaries

Отображение и экранные преобразования отделены от физических координат и DSP.
Главное окно владеет общим источником I/Q и передаёт приборам выделения.
ViewerCompute объединяет ResourceBudget (256 МиБ) и TaskScheduler (до
четырёх workers) для Spectrogram, Time Overview и I/Q Waveform. Типизированные кэши STFT
и Waveform имеют лимиты 128 и 8 МиБ. Full Span выполняет обзор в отдельной
фоновой задаче и использует Qt-free спектральный расчёт.

### Interfaces

Все четыре прототипа принимают IIqDataSource. MainWindow передаёт частотное
выделение как BasebandBand из Full Span в Spectrogram. Time Overview задаёт
пределы навигации Spectrogram и I/Q Waveform в SampleRange. Локальное
выделение Spectrogram ограничивает I/Q Waveform внутри этого интервала.

### Reuse / extension points

Переиспользовать спектральные вычисления, физические координаты и ресурсный контракт.

[Будущее проектирование компоновки и связей приборов](../../../todos/TODO_007_VIEWER_WORKSPACE/TODO.md).

### Implementation scope

На старте открыт Full Span. Time Overview занимает вторую вкладку, затем идут Spectrogram и I/Q Waveform.
Time Overview использует расчёт тайлов Waveform и отображает среднюю и пиковую
мощность всей полосы I/Q по временным интервалам.
Приборы используют демосигнал, открытую запись или поток Replay.
Прокрутка и масштабирование времени меняют набор видимых STFT-тайлов.
Сдвиг внутри прежнего набора тайлов использует существующие подписки
и изображения без повторного планирования. Spectrogram заранее строит до
одного соседнего растрового тайла за тик, когда видимая область готова.
Для соседних растров выделяется до 24 МиБ из бюджета Viewer. При сдвиге
записи на том же LOD готовые растры с полным покрытием публикуются до
следующей отрисовки. При холодном сдвиге в Atomic updates удерживается
предыдущий полный кадр с его временной шкалой.
При холодном зуме сохраняется совместимый предыдущий готовый вид до
полного Exact целевого viewport. При прогрессивном показе Exact заменяют
Sparse Preview по мере готовности. Qt-растр
использует сохранённые спектральные значения и меняет палитру
и границы dBFS без повторного FFT. Автоконтраст Spectrogram оценивает
уровни по готовому видимому растру. Размер окна Ханна и шаг STFT меняются
через панель Spectrogram, стартовые значения 256/64. Размер окна и шаг
входят в ключ тайла. При смене сетки устаревшие подписки освобождаются,
а атомарный режим держит готовый кадр с его временной шкалой до замены.

Full Span показывает максимум и среднюю линейную мощность по полной
частотной полосе. Для файла он обходит запись, для Replay использует
ограниченный диапазон у фронта. I/Q Waveform показывает I и Q на общей
оси времени и может ограничивать навигацию выбранным интервалом.
I/Q Waveform и Time Overview используют WaveformTiles и публикуют данные
вместе с временным интервалом кадра. Готовое покрытие из waveform-кэша
показывается при сдвиге сразу. При холодном сдвиге в режиме Atomic updates
предыдущий кадр сохраняет свою шкалу до готовности нового окна.
После частотного выделения Spectrogram вырезает область готового растра.
Масштабирование Y может показать нейтральное поле за границей полосы.
Время по X сохраняется.
При приближении отображаются исходные отсчёты, на обзоре — экстремумы
по ограниченному числу видимых интервалов. Волновые тайлы имеют постоянные
границы для выбранного уровня. До четырёх фоновых задач параллельно заполняют
ограниченный кэш. Для I/Q Waveform, Time Overview и Spectrogram коридор
составляет 100% видимого временного диапазона с каждой стороны в пределах
доступных данных. Видимые тайлы имеют приоритет P1,
коридор получает P2. Viewer передаёт всем приборам один диапазонный источник
из открытой записи GQRX или Anritsu по ADR-008. GPU renderer и рабочее
пространство приборов остаются отдельными инкрементами.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракт Viewer](#l3-viewer-presentation) |
| Source | [Главное окно и связи приборов](../../../src/app/main.cpp) |
| Source | [Открытие метаданных Anritsu](../../../src/app/AnritsuMetadata.cpp) |
| Source | [Прототип Full Span](../../../src/app/FullSpanPrototype.cpp) |
| Source | [Прототип спектрограммы](../../../src/app/SpectrogramPrototype.cpp) |
| Source | [Прототип I/Q Waveform](../../../src/app/WaveformPrototype.cpp) |
| Source | [Тайлы I/Q Waveform](../../../src/app/WaveformTiles.cpp) |
| Tests | [Переиспользование и параллельный расчёт тайлов](../../../tests/unit/app/WaveformTilesTest.cpp) |
| Tests | [Viewer.Startup](../../../CMakeLists.txt) |
| Evidence | [Управление Viewer и проверки](../../../todos/TODO_007_VIEWER_WORKSPACE/TODO.md#настройки-спектрограммы) |
| Evidence | [Импорт Anritsu offscreen](../../../todos/TODO_022_VIEWER_IQ_IMPORT/TODO.md#anritsu-offscreen) |
| ADR | [Измерения и LOD](../../adr/ADR-042-measurement-lod.md) |

## L2 roi-workflow

- Design: Accepted
- Implementation: Planned
- Verification: Not tested
- Scope: Хранение ROI, views, time crop, материализация и экспорт.

### Purpose and capabilities

Хранение ROI, views, time crop, материализация и экспорт.

### Owner and boundaries

Коллекция, чтение через views и DSP разделены согласно согласованным контрактам.

### Interfaces

Модель коллекции, IqSourceView, материализация и DSP export по ROI-1–4.

### Reuse / extension points

Переиспользовать PhysicalRoi, диапазонные источники и контракт координат.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [ROI-1–4](../contracts/ROI_CONTRACTS.md) |
| Source | None: реализация в данном scope ещё не начата |
| Tests | None: отдельные тесты этого компонента ещё не добавлены |
| Evidence | None: отдельная проверка этого scope ещё не выполнялась |
| ADR | [DSP export](../../adr/ADR-037-dsp-export.md) |

## L2 sdr-live

- Design: Accepted
- Implementation: Partial
- Verification: Partial
- Scope: Поддержка живых диапазонов, backends и ограниченной истории.

### Purpose and capabilities

Поддержка живых диапазонов, backends и ограниченной истории.

### Owner and boundaries

Источник сигнала, приложение и запись разделены в согласованных ADR.

### Interfaces

PacedIqSource реализует IIqDataSource и публикует доступный диапазон
файла или синтезатора по монотонным часам.
Контракты приёмника, истории и записи реализуются отдельно.

### Reuse / extension points

Сохранить диапазонный IO и обработку сегментов; SyntheticIqSource остаётся тестовым.
[Эксперимент Viewer с двумя режимами чтения](../../../todos/TODO_023_VIEWER_LIVE_SOURCE/TODO.md).

### Implementation scope

В `dev` доступны Replay из записи и поток синтетической ЛЧМ. PacedIqSource
оборачивает неизменяемый односегментный источник. В обычном Replay граница
публикации продвигается порциями по 10 мс и сохраняет 20 с доступной истории
поверх исходного файла или синтезатора. Viewer опрашивает источник каждые
125 мс и обновляет все три вкладки. Follow live управляет положением вида.
Аппаратный backend, многосегментный приём, буфер аппаратного потока и
Recorder остаются запланированными.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракт живых источников](#l3-sdr-live) |
| Source | [PacedIqSource](../../../src/core/io/PacedIqSource.cpp) |
| Source | [Подача снимков в Viewer](../../../src/app/main.cpp) |
| Tests | [Парное чтение raw I/Q и STFT](../../../tests/integration/FftStftIntegrationTest.cpp) |
| Evidence | [Численная проверка двух режимов](../../../todos/TODO_023_VIEWER_LIVE_SOURCE/TODO.md#local-verification) |
| Evidence | [Парная проверка приборов Viewer](../../../todos/TODO_023_VIEWER_LIVE_SOURCE/TODO.md#paired-viewer-smoke) |
| ADR | [SDR backends](../../adr/ADR-028-sdr-backends.md) |

## L2 recording

- Design: Accepted
- Implementation: Planned
- Verification: Not tested
- Scope: Запись потока I/Q и восстановление незавершённых записей.

### Purpose and capabilities

Запись потока I/Q и восстановление незавершённых записей.

### Owner and boundaries

Жизненный цикл записи описан в ADR; существующий sidecar/store сохраняет собственную границу.

### Interfaces

Форматы записи, метаданные и recovery по согласованным ADR.

### Reuse / extension points

Переиспользовать sidecar, сегменты и ресурсные ограничения.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракт записи и recovery](#l3-recording) |
| Source | None: реализация в данном scope ещё не начата |
| Tests | None: отдельные тесты этого компонента ещё не добавлены |
| Evidence | None: отдельная проверка этого scope ещё не выполнялась |
| ADR | [Recording recovery](../../adr/ADR-035-recording-recovery.md) |

## L2 post-mvp-analysis

- Design: Accepted
- Implementation: Planned
- Verification: Not tested
- Scope: Пост-MVP инструменты фазового, канального и спектрального анализа.

### Purpose and capabilities

Пост-MVP инструменты фазового, канального и спектрального анализа.

### Owner and boundaries

Границы отдельных приборов определяются ADR-051–053; существующие вычислительные ядра не дублируются.

### Interfaces

Интерфейсы отдельных инструментов уточняются при детализации по ADR-051–053.

### Reuse / extension points

Переиспользовать FFT, физические координаты и диапазонный IO.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Контракты инструментов](#l3-post-mvp-analysis) |
| Source | None: реализация в данном scope ещё не начата |
| Tests | None: отдельные тесты этого компонента ещё не добавлены |
| Evidence | None: отдельная проверка этого scope ещё не выполнялась |
| ADR | [Фазовый анализ](../../adr/ADR-051-phase.md) |

## L3 viewer-presentation

В эксперименте 3D Spectrogram максимум мощности в ячейке задаёт высоту (dBFS или процент мощности FS). Fit Z фиксирует максимум до следующего нажатия. Камера и шкала независимы от FFT. Разреженная выборка обозначается явно.
[Поверхность OpenGL 3.3](../../../src/app/SpectrogramSurface.cpp) создаётся при первом входе, сетка до 1024 × 512.
При вытеснении численного тайла используется индекс его растра до применения палитры (около 0,59 дБ на шаг при диапазоне 150 дБ).
Камера не изменяет запрос STFT. При уходе с графика удерживаемые клавиши сбрасываются.

[Шаблон для приборов Viewer](../../../todos/TODO_021_VIEWER_RESPONSIVE_VIEWPORT/TODO.md)
описывает переиспользование предвыборки, атомарной смены вида и отрисовки линий.
[TODO_024](../../../todos/TODO_024_SPECTROGRAM_RASTER_PREFETCH/TODO.md) описывает
растровую предвыборку, её лимит и проверку сдвига готовой области.

[TODO_020](../../../todos/TODO_020_WAVEFORM_SHARED_CACHE/TODO.md) задаёт
ключи тайлов I/Q min/max, P1 для видимых тайлов, P2 для соседей и порядок
освобождения вычислительных ресурсов. Видимые тайлы удерживаются CacheLease.

[TODO_022](../../../todos/TODO_022_VIEWER_IQ_IMPORT/TODO.md) описывает
открытие GQRX и Anritsu. Viewer сопоставляет DGZ с соседним XML и проверяет
метаданные производителя перед передачей CF32_LE записи в общее I/O.

Действующие ADR: [навигация](../../adr/ADR-009-navigation.md),
[views и измерения](../../adr/ADR-010-views-measurements.md),
[отрисовка спектрограммы](../../adr/ADR-011-lazy-spectrogram.md),
[waveform LOD](../../adr/ADR-018-waveform-lod.md) и
[LOD измерений](../../adr/ADR-042-measurement-lod.md).

## L3 sdr-live

Действующие ADR: [SDR backends](../../adr/ADR-028-sdr-backends.md),
[история сигнала](../../adr/ADR-030-air-history.md),
[источник I/Q](../../adr/ADR-032-iq-source.md) и [сегменты](../../adr/ADR-033-segments.md).

## L3 recording

Действующие ADR: [активная запись](../../adr/ADR-004-active-recording.md),
[форматы](../../adr/ADR-029-recording-formats.md) и
[восстановление](../../adr/ADR-035-recording-recovery.md).

## L3 post-mvp-analysis

Действующие ADR: [Phase](../../adr/ADR-051-phase.md),
[канальная waveform](../../adr/ADR-052-channel-waveform.md),
[selection spectrum](../../adr/ADR-053-selection-spectrum.md).
