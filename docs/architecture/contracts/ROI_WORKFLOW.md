# Уточнение ADR-010/034–035/037/049–050: поиск и исследование ROI

- Design: Accepted
- Implementation: Planned
- Verification: Not tested

## Уточнение ADR-010/034–035/037/049–050: поиск и исследование ROI

Статус: пользователь утвердил гибридный вариант C и термин ROI (Region of
Interest), не POI. Это самостоятельный согласованный пользовательский
workflow, не устройство Cache/Scheduler и не утверждение компоновки GUI.
Ручной поиск — первая очередь; автоматическое обнаружение — вторая очередь
развития. Готовый фрагмент сигнала можно открыть сразу, минуя поиск.

- Большая исходная read-only IQ-запись -> необязательный обзорный спектр
  всей записи (ограниченными FFT-блоками, не гигантский FFT; Max Hold,
  Mean Power, явно приблизительный Sparse Preview или Exact Aggregate) ->
  выбор одной/нескольких интересующих частотных полос или пропуск этапа ->
  прокрутка/масштабирование STFT, ручной поиск временных коридоров ->
  уточнение границ по времени и при необходимости частоте -> сохранение
  коллекции ROI -> детальный анализ выбранных фрагментов, с возможностью
  материализации отдельных записей в любой момент, включая пакетный экспорт.
  Виртуальный ROI по умолчанию, а не обязательное копирование при выделении.
  Частотный выбор ограничивает поиск/представление, не означает DSP.
- ROI — самостоятельная сущность предметной области на основе PhysicalRoi:
  временная область, время–частота, либо частотная область для поиска.
  Сохранение ROI, изменение границ и экспорт — отдельные операции.
  Коллекция сохраняется независимо от экспорта и восстанавливается после
  перезапуска. ROI хранит устойчивые ссылки на исходные данные, не C++
  pointer или только байтовое смещение. Семантические метаданные: ROI ID,
  имя, Source ID, расположение и revision/fingerprint исходника, сегмент,
  first sample + sample count (полуоткрытый диапазон), опциональная полоса,
  Fs, Fc (если известна), комментарий, tags, provenance и сведения об
  экспортированных производных. Переименование/перемещение источника —
  повторная привязка с проверкой идентичности; не принимать другой файл
  только потому, что путь совпадает. Контракт проверки и формат коллекции
  уточнены в ROI-1 ниже; оригинал нужен для virtual ROI, при его недоступности
  не подменять содержимое. Не копировать IQ для обычной маркировки.
- Виртуальный ограниченный view источника (концептуально IqSourceView)
  читает исходные IQ без предварительного копирования, сохраняет lifetime,
  координаты/привязку локальных индексов к абсолютным индексам источника,
  границы/сегменты/gaps. Одни и те же вычислительные инструменты и контракты
  чтения для оригинала, virtual ROI и отдельного файла. Не привязывать
  алгоритмы к способу хранения. Reuse физического cache оригинала при
  совпадении отсчётов, сетки STFT, границ окон и прочих параметров; при
  изменённой сетке/граничном поведении отдельный ключ. DSP производный
  источник имеет собственную физическую идентичность. Не выдумывать
  готовый API IqSourceView: архитектурный контракт ROI-2 ниже, точные
  сигнатуры согласовать с существующим IIqDataSource.
- Самостоятельный IQ-файл по запросу, пригодный для переноса и анализа без
  оригинала, с метаданными, ссылкой на исходную запись, исходными границами
  и параметрами всех выполненных преобразований. Различать Time Crop
  (неизменённые IQ), Time Crop + Frequency ROI (неизменённые IQ + метаданные
  полосы), Channel Extraction (реальный частотный перенос/фильтрация),
  Channel Extraction + Decimation (дополнительное уменьшение Fs).
  DSP — явная отдельная операция, не следствие прямоугольника. Учитывать
  переходную полосу/aliasing, опору фильтра, задержку/переходные процессы,
  фазу, корректные Fs/Fc и временную привязку, gaps; FHSS может требовать
  целого частотного коридора. Исходник никогда не изменяется. Форматы,
  writer/atomic commit и границы очередей уточнены ROI-3/4 ниже.
- Автоматический детектор позднее создаёт те же виртуальные ROI, что и
  ручной поиск, без создания тысяч копий IQ. Отбор и экспорт — по решению
  пользователя. Конкретные детекторы и этапы их разработки не утверждены.
- Сквозной сценарий приёмки: большой файл -> ручное выделение ROI (опционально
  предварительный частотный обзор) -> сохранение/повторное открытие коллекции
  -> детальный анализ без обязательного копирования -> самостоятельный файл
  по необходимости с provenance. Это уточняет прежнее описание «кандидат
  сценария» в ADR-050; компоновка, число приборов и последовательность
  действий не навязываются. В прежних ADR-037/049/050 общий IQ/DSP-экспорт
  отложен после Viewer. Теперь одобрен ручной ROI-workflow первой очереди
  с Time Crop в MVP (ROI-3). Общий DSP pipeline, конвертация, NCO/FIR/
  resampling, автоматический поиск — вторая очередь (ROI-4).

### 10. Shutdown и lifecycle (вариант C)

Статус: пользователь утвердил весь вариант C, метрики 10.14 и критерии
10.15. Уточняет ADR-005/019/043/044/048/049. Не вводить универсальный
lifecycle framework, Singleton или отдельный shutdown-поток на компонент.

**Независимые уровни закрытия.** Consumer shutdown: прекратить запросы и
prefetch потребителя, удалить его RequestHandle/подписки, освободить его
CacheLease, блокировать позднюю доставку; shared job продолжает выполняться
при наличии других подписчиков, иначе отменяется кооперативно. Не ждать
worker при закрытии инструмента. Source shutdown: закрытие представления
оригинала не закрывает источник, пока его используют IqSourceView/jobs.
Явное закрытие источника: Open -> Closing -> Closed, запретить новые запросы,
отменить или завершить активные чтения, не закрывать fd/mmap до прекращения
доступа. Сохранённые определения ROI остаются; независимые физически
корректные cache entries могут оставаться до LRU, закрытие не меняет ревизию
данных. Закрытая сессия не допускает дальнейшего доступа к источнику.

**Application shutdown.** Небольшой ShutdownCoordinator уровня приложения
с явными зависимостями управляет состояниями Running -> Closing requested
-> Quiescing -> Cancelling/Draining -> Releasing resources -> Stopped.
Повторный запрос идемпотентен. Перед необратимым этапом согласовать сохранение
или явный отказ от несохранённых ROI/settings, завершение или безопасную
отмену активного экспорта; можно отказаться от выхода на этом этапе.
Не удалять ранее опубликованные файлы или сохранённые ROI. Ошибки сохранения
явно сообщать; не считать несохранённые изменения сохранёнными.

- Остановить producers (таймеры, prefetch, refinement и прочие), закрыть
  admission обычных requests; отменить ненужные queued/active FFT, STFT,
  LOD, overview, измерения, не являющиеся частью сохраняемой операции.
  Shutdown policy определяется обязательствами логической операции, не P0–P3.
  Автодетектор второй очереди отменяется, принятые ROI сохраняются при выборе
  сохранения. Не порождать автоматические retry/обычные jobs при shutdown.
- Scheduler Running -> Quiescing -> Draining -> Stopped. Draining разрешает
  только продолжения ранее явно выбранных обязательных операций (save,
  Time Crop, будущий DSP export, их блоки и finalization); новых экспортов
  не принимать. Лимиты и backpressure сохраняются. Не блокировать
  продолжение разрешённой операции тотальным запретом новых физических jobs.
  Cancel экспорт кооперативно, не публиковать недописанный файл как готовый;
  уже завершённые результаты сохраняются, cleanup errors диагностируются.
- Кооперативный stop_source/stop_token: STFT между FFT frames; Selection FFT
  до/после неделимого вызова; waveform/LOD/export/DSP между bounded blocks.
  Нет forced thread termination, detached threads, ожидания самого себя,
  worker-wait-child в том же пуле. Отмена не прерывает произвольно FFTW или
  заблокированный системный I/O и не обещает жёсткий срок.
- Qt event loop остаётся живым до завершения обязательных операций; явно
  управлять quitOnLastWindowClosed/quit. Координатор принимает terminal
  completions независимо от lifetime consumer, проверяет JobId, subscription,
  GenerationId, revision. Worker удерживает свои ресурсы RAII, освобождение
  не зависит от успешной доставки GUI. Callback не под управляющим mutex.
- Job completion notification не доказывает возврат QRunnable::run или
  завершение деструктора runnable. После drain подтвердить реальную остановку
  пула; длительный waitForDone не в GUI и не внутри завершаемого пула.
  Финальное ожидание в GUI допустимо только когда подтверждена quiescence
  и оно не блокирует надолго. Использовать API минимальной поддерживаемой Qt6.

**Порядок зависимостей освобождения:** stop producers -> detach consumers ->
cancel/drain jobs и сохранение -> подтверждение фактического завершения
workers -> освобождение GPU ресурсов в корректном render context после
завершения их использования -> Cache/FFT contexts/plans -> источники после
последнего reader -> финальный ResourceBudget accounting -> итоговый лог и
выход Qt event loop. Независимые ресурсы можно освобождать раньше, когда
безопасно. FFTW planner create/destroy сериализованы; plan не уничтожать во
время execute; глобальный FFTW cleanup, если нужен, только после всех планов.
Cache clear удаляет lookup/ownership, не разрушает живые leases; shared state
безопасен для позднего lease release. GPU lifetime учитывает pending commands
и backend-specific synchronization. Не обнулять счётчики вместо освобождения.

**Диагностические пороги:** 1 s — отображать состояние завершения, 5 s —
предупреждение, 30 s — расширенная диагностика задержавшихся jobs/ресурсов;
предварительные настраиваемые пороги, не deadlines. Показывать причину и
время ожидания/stop request, разрешать отменить оставшийся экспорт, если
допустимо. Продолжать безопасный drain; timeout не даёт разрешения на
принудительное уничтожение. Принудительный выход ОС вне гарантий штатного
shutdown, атомарное сохранение и staged publication снижают риск потерь.

<a name="1014-shutdown-lifecycle-statistics"></a>

#### 10.14. Shutdown & Lifecycle Statistics

- Текущее lifecycle state, elapsed shutdown, длительность каждой фазы
  (quiescing, queue cancellation, draining, release), remaining active jobs,
  cancelled queued jobs, pending cancellations и cancellation latency.
- Active source readers, open IQ sources, active FFT contexts, live FFTW
  plans, outstanding cache leases, pending completion notifications,
  managed RAM remaining, GPU allocations/bytes remaining, unfinished exports,
  dropped late consumer deliveries, resource release errors.
- Длительность закрытия отдельных источников, превышения диагностических
  порогов, причина задержки; использовать snapshots существующих метрик,
  не дублировать счётчики. Финальный отчёт в существующую систему логирования.

#### 10.15. Критерии успешного штатного завершения

Все producers остановлены; очереди Scheduler пусты; InFlightRegistry не
содержит активных jobs; workers фактически завершены; active FFT context
leases, pending обязательные completions, active IQ readers, open managed
IQ sources, CacheLease и ResourceBudget reservations равны нулю; управляемые
GPU ресурсы освобождены; нет необработанных незавершённых экспортов;
изменения ROI Collection сохранены или явно отброшены. Ошибки не скрывать.
Ноль относится к управляемым ресурсам, не к RSS процесса (аллокатор, Qt,
внутренняя память библиотек могут сохраняться). Длительность и количественные
performance thresholds — вопрос 11 и baseline, не считать цели достигнутыми.

### Дополнительная диагностика вопросов 1–5 (утверждено)

Пользователь утвердил все дополнения и Synchronization Profiling. Использовать
общие счётчики и Performance Monitor ADR-048, не вводить отдельные подсистемы
или окна на каждую группу. Ниже дополнение к ранее утверждённым Memory,
Worker, Scheduler, Request & Deduplication и Prefetch & LOD Statistics;
ROI/Export/DSP и Shutdown Statistics остаются в силе.

**Вопрос 1: архитектурная независимость.** Отдельная группа не требуется.
Вопрос 11 должен проверить одновременные совпадающие cache-miss запросы от
1/2/4/8/16/32 потребителей: один физический job и одна копия payload при
неизменной физической идентичности, без отмены/инвалидации; служебные
метаданные подписок могут расти. Проверять также отсутствие зависимости от
числа, типов, экземпляров и компоновки приборов. Это инвариант теста, не
фактический результат измерений.

**Вопрос 2: Cache Identity & Invalidation Statistics.** Lookups/hits/misses,
hit rate (использовать общие счётчики вопроса 8); invalidation events,
invalidated entries/bytes (удалённые из lookup, не обязательно освобождённые),
source revision changes, tail tile replacements, preserved entries on append,
duplicate publications rejected. Причины: изменение данных, изменение
влияющих на интерпретацию метаданных, explicit clear, замена версии хвоста.
В тестах оркестрации проверить ноль инвалидаций из-за palette/dB range,
viewport pan/resize без изменения анализа и только смены конфигурации FFT
(новый ключ, старый остаётся LRU); Cache не знает о GUI. Invalidation и
LRU eviction раздельны, duplicate publication и stale revision rejection
различаются; не дублировать общие события между группами.

**Вопрос 3: Tile Geometry Statistics.** Target tile payload, actual tile
payload, frames per tile (расчётная ёмкость), valid frames per tile, full,
partial и oversized tiles, tile metadata overhead, tile creation duration,
payload allocation efficiency = фактические payload bytes / выделенная
ёмкость payload. Отдельно payload/target; oversized single frame допустим
при соблюдении hard budget, partial tail не ошибка. Длительности брать из
Scheduler, allocation/metadata из Memory Statistics (оценки маркировать).

**Вопрос 4: ResourceBudget Statistics.** Peak managed RAM, available budget
(max(0, limit-used)), active reservations, reservation requests, granted,
deferred (временная нехватка, не ошибка), impossible (принципиально не
помещаются), reservation rollbacks, memory wait Median/P95/Max (общий
Scheduler snapshot), over-budget bytes max(0, used-limit), over-budget
duration, budget resize count. Различать логический запрос допуска и
повторные попытки, фиксировать семантику счётчика; не суммировать повторно
ожидающие jobs. Over-budget после shrink не равен утечке и не разрешает
новые увеличивающие расход выделения. Сохраняются все Memory Statistics 4–5.

**Вопрос 5: Cache Lifecycle & Eviction Statistics.** Current cache entries,
pinned/unpinned entries, retired entries, outstanding leases/peak, evictable
bytes (pinned/retired bytes из Memory Statistics). Eviction count/bytes,
eviction attempts, eviction blocked by pinning, eviction duration,
cache publications, retired bytes released (фактическое освобождение).
Причины eviction: локальный cache limit, общий ResourceBudget pressure,
уменьшение бюджета. Invalidation не считать eviction. Lease holding time,
retired lifetime (Median/P95/Max по завершённым наблюдениям), возраст oldest
pinned result / oldest active lease / oldest retired entry. Долгое владение
само по себе не ошибка. Сбор bounded, без GUI-зависимости Cache.

**Synchronization Profiling (вопросы 4–5, 7–8).** Только Profiling: Cache
mutex wait/hold duration, ResourceBudget mutex wait duration, Scheduler
synchronization wait; распределения задержек. Не инструментировать каждый
mutex в Normal, не усложнять архитектуру до lock-free ради метрик. Обязательные
проверки владения, учёта ресурсов и безопасности работают во всех режимах.

**Общие правила для всех диагностических групп.** Normal — минимальные
счётчики состояния и ошибок, Diagnostic — расширенные snapshots, Profiling —
подробные latency distributions и критические секции. Один источник
показателя; различать gauges (текущее), counters (накопленные события),
peaks (с начала измерения), Median/P95/Max (ограниченная выборка/агрегация).
Без наблюдений N/A, не ложный ноль; steady_clock для длительности;
bounded history и overhead, reset статистики не меняет вычислительное
состояние/ресурсы, GUI/worker не блокируются ради сбора. Согласованные
знаменатели, единицы, категории и причины; недоступные и оценочные значения
отмечать. Все демонстрационные числа из обсуждения — не реальные измерения
и не acceptance thresholds. Предварительные цели и тесты утверждены в вопросе 11 ниже; окончательные performance thresholds уточняются по baseline.

### Вопрос 11. Тестирование, профилирование и приёмка (C)

Статус: утверждено пользователем 2026-12-12, включая ориентиры 11.18,
performance baseline, критерии 11.25, порядок 11.26 и разделение CI-профилей.
Дополняет ADR-048/049; это контракт будущей реализации, не результаты тестов.
Correctness, safety и resource control — строгие требования; performance
измеряется на документированной конфигурации. Не вводить формальный процент
coverage как замену проверке контрактов, отказов и конкурентных сценариев.

**11.3–11.14. Матрица проверок.** Связывать тесты с ADR/разделами контракта,
без отдельной системы управления требованиями. Детерминированные unit tests
с fake IQ sources, controlled jobs/clock и управляемыми точками синхронизации;
не полагаться на произвольные sleep или порядок планирования OS. Реальную
конкурентность проверять отдельно; воспроизводимые случайные последовательности
с seed в отчёте. Обязательные сценарии:

- Q1: 1/2/4/8/16/32 потребителя одного отсутствующего физического результата
  при одновременных подписках без отмены/инвалидации: один job и один payload;
  разные ключи не объединяются; смешанная нагрузка разных источников,
  перекрывающихся ROI и оригинала. Служебные подписки могут расти.
- Q2–3: palette/dB/pan/resize не инвалидируют физически корректные результаты;
  FFT/window/quantity/geometry создают соответствующие ключи, ROI reuse только
  при совпадении физической опоры; append сохраняет полные неизменившиеся тайлы,
  partial tail получает новую immutable версию, изменённые данные исключают
  затронутые результаты; stale publication rejected. Проверять произвольные
  положительные FFT sizes, нечётные/не power-of-two, границы сегментов, partial
  tiles, checked arithmetic индексов, кадров, byte sizes и overflow.
- Q4: concurrent reservations, deferred/impossible requests, rollback частичного
  допуска, отмена/исключения, hot resize, idle/unpinned eviction, retired
  accounting, transfer in-flight -> Cache без двойного учёта. Managed RAM не
  превышает лимит при неизменном бюджете, кроме сохраняющегося допустимого
  превышения после shrink; запрещён рост до освобождения/повышения лимита.
  Все reservations тестовой операции возвращаются. RSS/PSS измеряются отдельно.
- Q5: byte-size LRU, multi-entry eviction, skip pinned, lease copy/move/destruct,
  invalidation pinned, retired payload остаётся физически валиден до последнего
  lease, lease переживает Cache, acquire vs eviction. Проверять фактическое
  уничтожение payload, не только счётчики.
- Q6–7: active workers/context limits (при shrink допустим drain старых active),
  hot increase при наличии RAM, bounded queues/subscriptions, rollback, отмена,
  blocked memory/context jobs не занимают worker; P0/P1 overload явно, P2 drop,
  P3 backpressure без потери обязательного запроса. Weighted 8:4:2:1 при всех
  насыщенных ready queues без aging/resource constraints — доля admissions,
  не CPU time; fake-clock aging 2 s до P1, RR групп, work-conserving, bypass
  blocked head, прогресс обязательных больших jobs при освобождении ресурсов.
  Не обещать прогресс при бесконечно удерживаемых ресурсах.
- Q8: acquire/evict, publish/invalidate, attach/last detach, cancel/complete
  (один terminal outcome), old JobId vs successor, resize/reserve, context
  release/pool resize, source close/read, consumer destruction/delivery,
  shutdown/submit; stale generation и source revision, coalesced bounded
  delivery, independent cancellation. Контролируемые interleavings и stress.
- Q9: synthetic CW/impulses/noise/multiple channels/chirp/FHSS. Exact Max по
  всем требуемым кадрам, Exact Mean weighted by valid count в линейной шкале
  с обоснованным numerical tolerance; partial/gaps и границы, sparse preview
  явно approximate и может пропустить короткий burst. Точные сравнения с
  полным STFT, не пикселями. Prefetch pressure/direction/cancellation,
  exact refinement заменяет актуальный preview; измерять пользу и стоимость.
- ROI: JSON roundtrip точных координат, missing/moved/modified source и relink,
  strict bounds/absolute mapping/nested ROI, общий Cache и lifetime после
  закрытия original view, Time Crop 100% byte comparison + SHA-256 + metadata,
  batch cancel сохраняет завершённое, provenance, reopen независимо от оригинала.
  DSP/filter/resampling/user blocks — отдельная программа тестов второй очереди.
- Fault injection: allocation failure, read/short read, revision change,
  disk-full/write/sidecar failure, failure сохранения коллекции (старая версия
  остаётся), failure обновления ссылки после публикации (готовый export остаётся),
  compute exception с terminal state/rollback, блокирующее чтение при shutdown.
  Использовать test doubles, не исчерпывать реально RAM/системный диск.
- Q10: idle/queued/FFT/STFT/export/ROI/read/retired/late completion shutdown,
  повторный запрос, превышение диагностических порогов; finish/cancel export,
  полная проверка 10.15, включая фактическую остановку pool и освобождение
  ресурсов. Timeout не основание уничтожать ещё используемые ресурсы.

**11.15–11.16. Нагрузки и fixtures.** Short stress 10–30 s, extended 5–15 min,
soak 1–8 h — предварительные длительности. Проверять накопление памяти,
leases/registries/queues/notifications/FD/plans/diagnostic history и деградацию
после прогрева; допустимый рост кешей до устойчивого состояния не утечка.
Tiny (bytes–KiB), Small (1–64 MiB), Medium (256 MiB–2 GiB), Large (10–100 GiB),
Extra large (100 GiB+) — классы тестовых записей. Большие файлы не хранить
в Git; reproducible generator с параметрами/seed, реальные файлы для I/O perf.
Virtual/sparse fixtures допустимы для больших offsets, но не заменяют реальный
дисковый workload. Длительные тесты не обязательны на каждый commit.

**11.17–11.21. Профилирование.** End-to-end request -> queue/resource wait ->
compute -> publication -> delivery -> render; измерять этапы отдельно,
Median/P95/Max, P99 при достаточной выборке, число наблюдений и длительность.
Предварительные ориентиры 11.18 (не универсальные CI gates и не замеры):

| Показатель | Ориентир |
|---|---:|
| Scheduler nonblocking submit P95 | ≤ 1 ms |
| Ready CPU Cache acquire P95 | ≤ 1 ms |
| GUI navigation control P95 | ≤ 16.7 ms |
| Delivery small ready result to GUI P95 | ≤ 50 ms |
| Ordinary bounded-job cancellation P95 | ≤ 100 ms |
| Normal diagnostics overhead | ≤ 2% |
| Diagnostic mode overhead | ≤ 5% |

Уточнить на эталонной конфигурации. Navigation control не означает полный
рендер новой спектрограммы за 16.7 ms. Неделимые FFT, blocking I/O, GPU sync и
запись измеряются отдельно; stop_token не гарантирует жёсткий deadline.
Overhead сравнивать на одинаковом workload с минимальным инструментированием,
без выключения safety/resource invariants. Worker scaling: S(W)=T(1)/T(W),
E(W)=S(W)/W; подобрать фактический оптимум и проверить default CPU−2, без
требования линейного ускорения. Cold/warm Cache, prefetch off/on на одинаковых
traces, exact/sparse, single/multiple consumers: first useful result latency,
physical jobs, CPU time, memory, interactive latency и throughput. Не требовать
универсального hit rate; оценить пользу prefetch против стоимости. Memory:
steady-state, peak/reservations, retired/pinned/idle workspace, RSS/PSS/mappings;
учитывать allocator/OS/file-backed memory, проверить lifetime и sanitizer results.

**11.22–11.23. Профили и baseline.** Сохранить существующий CI и все настройки
анализаторов/пороги/suppressions. Standard CI — GCC/Clang, GoogleTest/Qt/CTest
unit/integration, clang-format, clang-tidy, Cppcheck, Lizard, ASan/UBSan, TSan;
короткие детерминированные concurrency/fault/cancel/budget/lifetime tests и
короткий stress остаются в стандартном контроле. Extended Stress — расширенные
конкурентные нагрузки; Performance — optimized build без sanitizers;
Soak — длительная устойчивость. Полная приёмка подсистемы требует всех четырёх
профилей с фиксацией baseline. После приёмки Standard CI остаётся обычным
прогоном; углублённые профили не запускаются на каждый commit, повторяются
при существенных изменениях/регрессиях, крупных milestones и релизах.
Названия/состав GDI profiles и их CI wiring уточнить при реализации; GDI CI
запускать только по отдельному заданию, свежие capabilities перед запросом.

JSON benchmark report + человекочитаемый отчёт: Git HEAD, build flags/type,
compiler/Qt/FFTW versions, CPU/GPU/RAM/storage, Scheduler/ResourceBudget,
FFT/STFT settings, dataset identity/seed, diagnostic mode, workload/repetitions,
число наблюдений/длительность и результаты. Сохранять воспроизводимый baseline,
сравнивать только сопоставимые конфигурации. Воспроизводимая деградация >10%
— повод для обязательного исследования, не автоматический CI fail; автоматические
performance gates только после оценки стабильности среды и отдельного согласования.

**11.24–11.25. Приёмка.** Сквозной MVP workflow: большая запись (например,
100 GiB), опциональный overview, STFT pan/zoom/prefetch/LOD, ручные ROI,
несколько virtual views, FFT/STFT/Waveform/Measurements, hot resize RAM/GPU/
workers, batch Time Crop/provenance, сохранение/reopen коллекции, shutdown под
нагрузкой. До появления GUI/ROI принимать Cache/Scheduler с тестовыми
потребителями; полная end-to-end приёмка Viewer позднее. Строгие условия:
все обязательные тесты и существующие проверки качества проходят, нет новых
или необработанных обязательных/существенных замечаний анализаторов, нет
обнаруженных ASan/UBSan/TSan ошибок, нарушений памяти/очередей/подписок,
повторных физических вычислений при одновременной дедупликации, stale
consumer results, use-after-free, ошибочно опубликованных partial results
или неполных экспортов как complete. Штатный shutdown соответствует 10.15.
Performance измеряется и фиксируется отдельно, ориентиры уточняются baseline;
не подменять отсутствие измерений демонстрационными числами. Отдельно проверять
диагностику 1–10 и ROI: корректные gauges/counters/denominators/N/A, bounded
history, reset без влияния на ресурсы, overhead, profiling-only mutex timings.

#### 11.26. Утверждённый порядок реализации

**11.26. Утверждённый порядок реализации.**

1. ResourceBudget и RAII reservations.
2. Typed Cache, LRU, CacheLease.
3. STFT keys, tile geometry, revision handling.
4. FftContextPool.
5. TaskScheduler и priority queues.
6. InFlightRegistry, subscriptions, cancellation.
7. Prefetch и LOD.
8. Integration, diagnostics, shutdown.
9. Stress tests и sanitizers.
10. Profiling и фиксация baseline.

Метрики и тесты каждого компонента реализуются сразу вместе с ним;
интеграционные тесты наращиваются постепенно. Commit и GDI push после каждого
значимого этапа (и согласно действующим правилам сохранения работы).
Согласование архитектуры завершено 11/11; базовый этап 1 реализован,
Standard CI, углублённые CI profiles, benchmarks и фактическая приёмка
ещё не выполнены. Не смешивать согласование с готовностью
кода; не переносить GUI или DSP второй очереди в текущую реализацию Cache.

#### 11.28. Integrated Self Benchmark & Build Provenance

[Контракт 11.28](SELF_BENCHMARK.md) · [ROI-1–4](ROI_CONTRACTS.md).

Конкретная компоновка GUI и приборов не утверждена. Блок ROI-1–4 согласован (см. ниже).

