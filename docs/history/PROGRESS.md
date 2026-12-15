# Состояние IQScope

## Текущее состояние (2026-12-12)

- Утверждена Hierarchical Agent-Oriented Documentation (D1–D10), включая
  L0–L4, обязательный Reuse Before Invention, отдельные ADR, канонические
  контракты, независимые статусы и миграцию без потери решений. Создан
  переносимый пилотный шаблон [agent-driven-development](../../agent-driven-development/README.md):
  starter, шаблоны документов, migration/validation guides, Python checker
  и тесты. Проверка starter: 26 Markdown, 0 ошибок/предупреждений; 7/7
  unittest на Python 3.13.5. Это проверка каркаса, не приёмка IQScope.
  Действующие docs и AGENTS пока не реорганизованы. После исследования TODO
  Chatter и внешних систем пользователь приостановил остальные работы до
  завершения универсального шаблона. Зафиксирован проект дополнения
  [D11–D27](../../agent-driven-development/TASK_MANAGEMENT_DESIGN.md): TODO, inventory,
  independent status axes, dependencies/ready, dedup, AC/DoD, evidence, tasks.py.
  Следующий шаг — согласовать оставшиеся детали, реализовать и проверить
  расширение шаблона (пока starter 0.1, TODO CLI не реализован). Все новые
  согласования и дополнения сохранять [внутри шаблона](../../agent-driven-development/AGENTS.md). Затем
  инвентаризация и миграция IQScope с сохранением всех норм, проверка
  навигации и commit/GDI push. Только после этого разобрать сообщённый
  пользователем CI FAIL ResourceBudget (job d80a4f3d39a74306acfa966af2caad81;
  артефакты результата пока не исследованы), исправить и повторить CI
  по разрешению; далее BuildInfo/Self Benchmark. LoRa Chatter не изменять.
- Последняя сверка GDI pull PULLED: local/remote HEAD
  `14ea6bfc40f05904108b6df0d396630d5bffbff5`, publication
  `6e221d0e26ed3efc11f5e5f0fe171db3c8d085b4ee9de3d0bfd186eacaea72e1`,
  receipt `e66a0cfe510248358be2f03565bcd90e` PUBLISHED по master pointer,
  worker hatuncevk. Только фиксация TODO-модели и плана; исходники, CI,
  анализаторы и действующий starter не менялись.
- GDI pull PULLED: local/remote HEAD
  `27d93d3318ffe15ad542ff964788774fb71dc51c`, publication
  `a1120c28e96b3edad6492c975b102d3baefd052014819ff75e13c892375ec903`,
  receipt `9cbeb3acaf2c4aa5951c126e8380df81` подтверждён master pointer;
  worker hatuncevk. Код приложения, CI и настройки анализаторов не изменены.
  Внешний CI в этом шаге не запускался.

- Пользователь утвердил дополнение 11.28 Integrated Self Benchmark & Build
  Provenance: постоянное Help -> Benchmark... в Qt Viewer, BuildInfo/Git SHA
  и SystemInfo, реальные production suites, расширяемые по мере разработки,
  JSON/HTML/optional CSV/log и автоматический ZIP каталога каждого запуска.
  Инфраструктура после проверки ResourceBudget Standard CI, до 11.26.2;
  начальные FFT/STFT и ResourceBudget suites, затем добавлять следующие.
  Архитектурные требования и ROADMAP обновлены; реализация не начата.
- GDI pull PULLED: local/remote HEAD
  `76092b740de5c8d90aa0e85172963e4b99bbeb95`, publication
  `e6300cff2a25322dd45a95b7e99c2856a0788b091e8baf759b54dc37d4211f11`,
  предыдущий receipt `84bf992ea45c48929d9990f4828fa756` подтверждён master
  pointer; worker hatuncevk. Standard CI profile full ранее отправлен, job
  `d80a4f3d39a74306acfa966af2caad81` для этого HEAD, результат в этом шаге
  не проверялся. Только документация; новые CI запросы, сборки и benchmarks
  не запускались, настройки анализаторов не менялись.

### Базовая реализация ResourceBudget

- Начат этап Cache/Scheduler 11.26.1: базовый Qt-free ResourceBudget и RAII
  MemoryReservation реализованы (`include/iqscope/resources`,
  `src/core/resources`). Атомарный допуск с Granted/Deferred/Impossible/
  InvalidRequest, checked sizes, move-only lifetime, перенос charge без
  дублирования, shrink/reset/rollback, hot resize, exact/estimated categories,
  availability revision, snapshots, counters/peak/over-budget duration,
  profiling-only bounded mutex wait (256 samples) и reset статистики.
  Linux ProcessMemoryStats: VmRSS/VmHWM/RssAnon/RssFile/VmSize/Pss/Swap,
  optional на отсутствующие поля, отдельно от admission.
- CMake подключает два новых source и два GoogleTest-файла (20 tests: 17
  ResourceBudget, 3 ProcessMemoryStats). В локальном окружении production
  source компилируется GCC 14.2 и Clang 17 с флагами проекта + -Werror.
  Изолированно те же 20 тестовых тел через временный assertion adapter вне
  репозитория: GCC 20/20, Clang 20/20, Clang ASan/UBSan 20/20,
  GCC TSan 20/20, exit 0. Не эквивалент штатного GoogleTest/CI.
  Проверка configure (GUI OFF, fetch OFF) остановилась на отсутствии
  development pkg-config fftw3f; GoogleTest/Qt/анализаторы недоступны.
  Системные пакеты не устанавливались, настройки анализаторов не менялись.
  GDI CI, Standard CI, benchmarks и углублённая приёмка не запускались.
- После проверки Standard CI для этапа 1 — инфраструктура 11.28, затем
  typed Cache/LRU/CacheLease. Budget не подключён к имеющемуся FFT/выделениям: интеграция
  с Cache/FftContextPool/Scheduler, локальные caps, eviction, wait notification,
  GPU, mapped IQ и диагностический GUI — последующие этапы. Исправлен
  оставшийся устаревший абзац AGENTS о немедленном выходе (уже утверждён Q10).
- GDI pull PULLED из опубликованного master, local/remote HEAD
  `997a5a33f7534da3f06529363a5646b74d48b742`, receipt
  `7e7e12afba744dd5a1ce949d936b05aa`, publication
  `411dd64c27bafd7d01a5122e68242cbc343d31de1e58aefce2addd1a2b11cad4`,
  worker hatuncevk. Checkout чист до начала реализации.

### Предыдущее завершение архитектурного согласования

- Пользователь утвердил C по вопросу 11, включая 11.18, performance baseline,
  11.25 и 11.26. Уточнение профилей: Standard CI сохраняет все сборки, unit/
  integration, static analysis, ASan/UBSan, TSan и короткие concurrency checks;
  полная приёмка требует также Extended Stress, Performance и Soak + baseline.
  После приёмки углублённые прогоны не нужны на каждый commit; повторять при
  значимых изменениях/регрессиях. Ориентиры предварительные, >10% воспроизводимой
  деградации — расследование, не CI fail. Зафиксированы матрица проверок, fault
  injection, fixtures, profiling/report, строгие критерии и порядок 11.26.
- Архитектурное согласование Cache/Scheduler завершено 11/11, ROI 4/4,
  диагностика согласована. Следующий этап реализации — ResourceBudget и RAII
  reservations, с тестами и метриками. Реализация ещё не начата.
- GDI pull PULLED: local/remote HEAD
  `0e35c1ed68a925cde3e71ab3491bf30f719807ba`, предыдущий receipt
  `c52e979f55be4f7a89912dc7933578da` опубликован по master pointer,
  publication `64d9e2d626534fedc0e181a648eef552cd14ee3ad1702078166f769ec03afd03`,
  worker hatuncevk. Только документация; код, tests, CI wiring, настройки
  анализаторов не изменены, CI и benchmarks не запускались.

### Предыдущее согласование shutdown и диагностики 1–5

- Cache/Scheduler: пользователь утвердил C по вопросу 10, включая Shutdown &
  Lifecycle Statistics 10.14 и критерии 10.15. Независимые consumer/source/app
  shutdown, stop producers/admission, cooperative cancellation/drain с
  разрешёнными продолжениями save/export, живой Qt event loop, фактическая
  остановка workers до освобождения ресурсов, timeout только диагностика.
  ADR-005 и связанные требования уточнены: штатный выход без ожидания
  фактического завершения workers больше не допускается.
- Пользователь утвердил все дополнительные диагностические метрики 1–5 и
  Synchronization Profiling. Вопрос 1 — интеграционные тесты независимости,
  вопросы 2–5 — Cache Identity & Invalidation, Tile Geometry, ResourceBudget,
  Cache Lifecycle & Eviction; общий bounded сбор, единые счётчики, N/A,
  steady_clock, reset без изменения ресурсов; mutex profiling только Profiling.
  Диагностика 6–10 и ROI-2–4 остаётся утверждённой. Согласовано 10/11;
  следующий вопрос 11 — тесты, профилирование, критерии приёмки.
- GDI pull подтверждён: локальный и удалённый HEAD
  `b9117abbd64e7b4b7e9fa9e76a5aa4941a86448a`, worker hatuncevk,
  предыдущий receipt `e3693cb463f34677a47477b56de50579` PUBLISHED,
  publication `f25ebca8e2f534dd3958243efdd2afaef899834f0568114a77697e27cc8856aa`.
  Checkout был чистым и совпадал с remote. Использован локальный опубликованный
  пакет. Изменены только пять документов; исходники, тесты, анализаторы не
  изменены, сборка/CI не запускались. Реализация Cache/Scheduler не начата.

### Предыдущее согласование ROI-1–4

- Пользователь утвердил C по ROI-1–4: `.roi.json` multi-source и проверка
  источника, immutable IqSourceView с original grid default, shared cache,
  Time Crop/Time Crop + Frequency ROI в MVP (byte-identical CF32_LE,
  JSON sidecar/provenance, 4 MiB blocks, batch, SHA-256, staged publish).
  Все метрики ROI-2 §2.12, ROI-3 §3.14, ROI-4 §4.12 приняты.
- Вторая очередь: SigMF, дополнительные IQ форматы, автоматический ROI,
  DSP-преобразования (NCO, FIR LP/HP/BP/BS, integer/rational resampling,
  Separate Channels/Combined Band), stateful bounded pipeline. Пользователь
  отдельно потребовал совместимость со будущим программным графом и
  библиотечными/user-made DSP-блоками; существующий ADR-038 сохраняется,
  конкретный механизм расширения и алгоритмы согласуются позднее.
- Изменены только пять проектных документов. Реализация ROI и DSP не начата;
  исходники, тесты, анализаторы не изменены; сборка/CI не запускались.
  На том checkpoint предстояли вопросы 10–11; вопрос 10 согласован выше.
- Checkout восстановлен из опубликованного master
  `2409ee2be91b0d526ed5a664f437228d4adeab4e`, worker hatuncevk;
  receipt `af74425f2dc14ae6bf0326fb7c57fb55` PUBLISHED подтверждён указателем,
  publication `4322c22e9ade7acf1288ed182059ce99a989bf4eddc3f7c2b26905e5f3928c96`.
  Сохранённые AGENTS/ROADMAP/PROGRESS идентичны опубликованным.

### Предыдущее согласование вопросов 6–9 и ROI-workflow

- Cache/Scheduler: дополнительно утверждены C по вопросам 6–9 со всеми
  диагностическими метриками (6.8/7.9/8.12/9.13). W=max(1, logical CPU-2),
  private QThreadPool и bounded exclusive FftContextPool; bounded queues
  32/128/64/32 (256), веса 8:4:2:1, aging 2 s до P1 (не prefetch), RR групп,
  resource admission/backpressure; InFlightRegistry, RAII RequestHandle,
  4096 подписок, independent cancel/generation/revision; направленный P2
  prefetch 2+2 по умолчанию, временной LOD 2^L, линейные Max/Mean, Exact
  Aggregate и явно приблизительный Sparse Preview. Согласовано 9/11.
- Утверждён гибридный ROI-workflow C (ROI, не POI): ручное исследование
  большой записи, необязательный обзор полос, временные/частотные ROI,
  сохраняемая виртуальная коллекция, детальное исследование и отдельные
  IQ-файлы по запросу с provenance. Автоматический поиск — вторая очередь.
  На этом checkpoint ROI-1–4 ещё предстояли; теперь согласованы выше.
  Конкретный UI не утверждён.
- Перед документированием checkout восстановлен GDI pull из опубликованного
  master `eb0967fafb8d6318282961f9686b5e60232dd4ca`, worker hatuncevk;
  предыдущий receipt `c36b7af9b6584745a7b56832c393de9d` PUBLISHED подтверждён
  указателем master, publication
  `43f75e6208b55d699dfcef26434f2896a6a75599fd5c55098b7c60ead9ab5517`.
  Сохранённые AGENTS/ROADMAP/PROGRESS идентичны опубликованным. Изменены
  только документы; реализация, сборка/CI не запускались, настройки
  анализаторов не изменены.

### Предыдущее согласование вопросов 1–5 (2026-12-12)

- Cache/Scheduler: пользователь утвердил C по вопросам 1–5 и отдельно
  уточнение учёта памяти к вопросам 4–5, включая весь набор диагностических
  метрик пункта 7 обсуждения. Зафиксировано в docs/ARCHITECTURE.md, AGENTS.md
  и ROADMAP.md. Общая управляемая RAM 512 МиБ, CPU STFT cache 256 МиБ внутри
  общей RAM, отдельный GPU budget 128 МиБ, целевой payload 1 МиБ; горячая
  настройка, RAII reservation/lease, учёт capacity, пиковых выделений и
  retired, без двойного учёта, независимое измерение RSS/PSS/mmap.
  На момент этого checkpoint было согласовано 5/11; следующие решения
  зафиксированы в текущей сводке выше. Реализация не начата. Только документация;
  анализаторы, исходники и тесты не изменены, новый CI не запрошен.
- Перед документированием выполнен GDI pull с 332c426 на
  87b06ae98a635b89b93ba15021b4f1820e081b88 (fixed local ci), worker
  hatuncevk: скрипт run_full_ci.sh заменён на run_full_ci_act.sh.
  Пользователь сообщил о переходе локального CI на тот же act-образ,
  что и у GDI worker; этот переход не меняет архитектурные контракты.

### Предыдущие результаты (2026-12-11)

- Local Full CI log supplied by user (`run_full_ci(1).log`): environment
  PASS (Qt 6.2.4), GCC 149/149 PASS including the permission test, incremental
  build; Clang compilation FAIL in FftStftIntegrationTest.cpp:87–88 while
  instantiating ranges::subrange of istreambuf_iterator with libstdc++ 12.
  Exact Clang version and tested Git HEAD not recorded in the log. Later
  stages not reached. Replaced subrange with the four-iterator overload of
  ranges::equal in IqFixture::matchesBytes; retained independent binary reread,
  exact content/length comparison and no extra full-size buffer. Removed the
  unused ranges header. Extracted the actual updated IqFixture for standalone
  real-file checks: GCC 14 and Clang 17 -Werror, Clang ASan/UBSan PASS (nine
  assertions each, including both length mismatches, byte mismatch, empty
  files and unchanged file). Not full CTest; local user compiler combination
  and static checks still require verification. No analyzer changes. Cache/
  Scheduler architectural discussion paused at user's request, no implementation.

- FFT/STFT Core: вычислительный этап закрыт 2026-12-11. Финальный Full CI
  `a3a9ccef9a2a4a5b8b9724ce9f0798a3`, HEAD
  `2b60d064163f5b0812446aeae364ea3802aa5c3a`, worker hatuncevk, profile full,
  PASS, exit 0, 328.6 s. Проверены SHA-256 пакета
  `9688b32646edf409c5b8f9564eefdacb04c754c5ae919c0fb6c55884526a0782`,
  всех артефактов, result.json, final-status.json и build.log; опубликованный
  master совпадает с проверенным HEAD. GCC/Clang: по 149 зарегистрированных
  тестов, 148 PASS и один SKIP (permission test
  RecordingMetadataStoreTest.KeepsOriginalFileWhenAtomicWriteCannotOpen)
  в каждой сборке; ASan/UBSan и TSan: по 121 PASS. Итого 538 PASS, 2 SKIP,
  0 FAIL из 540 зарегистрированных запусков. Environment, clang-format,
  clang-tidy, Cppcheck и Lizard PASS. Lizard: 3048 NLOC, 237 функций,
  средний CCN 3.1, 0 превышений (CCN >10, length >80, parameters >5).
  После рефакторинга CCN/parameters: SelectionFft::compute 9/5,
  StftEngine::compute 9/5, source timeToSample 9/2, SpectrumResult ctor 5/4.
  Пороги анализаторов не изменены; ранее пользователь согласовал точечное
  исключение Cppcheck для асинхронной отмены. Пропущенный permission test
  не относится к FFT/STFT; сохраняется проверка вне root CI. По команде
  пользователя фиксируется закрытие только текущего вычислительного ядра;
  не приёмка Viewer или ADR-051–053 целиком. Следующий этап — детализация
  Cache/Scheduler (ADR-013–015/017/019/020/043–045): ключи, bounded memory,
  pinning/lease, coalescing, приоритеты, отмена, stale results и worker pool.
  Реализация Cache/Scheduler ещё не начата. Рендеринг, UI, общий бюджет,
  экспорт, калибровка и практическая приёмка GQRX/LoRa остаются открытыми.
  Текущий коммит закрытия изменяет только документацию; новый CI не запущен.

- Full CI 2686434524b34cd2aa5a600187200daf, HEAD
  c1a69389bf04101477efb8ef392cdca458ce0d2d, profile full, worker hatuncevk:
  GCC/Clang stages and clang-tidy PASS; Cppcheck FAIL on repeated asynchronous
  stop-token check (identicalConditionAfterEarlyExit); format diagnostics in
  four files; subsequent stages not reached. Published user changes d83d1ca
  and merge 35fc738 preserve the cancellation checks and enable the targeted
  inline Cppcheck suppression. Applied the exact formatting diff from the
  failed CI log to the four files; verified whitespace-only source changes
  and git diff --check. No further analyzer settings or suppression changes.
  Local full toolchain unavailable; no new tests claimed for this formatting
  increment. Full CI still required to confirm refactor and Lizard metrics.

- Full CI 1e76738de54147a38827a969062538ba, HEAD
  cef9bef706e9de32dccb1cb04f96e1feb45bf788, worker hatuncevk, profile full,
  PASS (307 s); verified result archive and artifact SHA-256. GCC/Clang:
  147 registered tests each, one permission test skipped in each; all
  executed tests passed. ASan/UBSan and TSan: 119/119 each. Clang-tidy and
  Cppcheck PASS; non-blocking format diagnostics at FftStftIntegrationTest
  and four Lizard findings. Review requested before Cache/Scheduler.
- Complexity review: split SelectionFft validation of ROI, segment resolution,
  output validation, read verification and window/padding from orchestration;
  SelectionFftRequest groups ROI/quantity/payload budget (compute: 7 -> 5
  arguments). SpectrumResult::Request groups source, samples, quantity and
  budget (constructor: 7 -> 4 arguments). STFT frame validation and visible
  segment time lookup are separate helpers. Numerical, ownership, error
  priority, cancellation and read-only IO contracts unchanged. Applied exact
  previous CI format correction; updated call sites; added mismatch-before-
  workspace-write and visible-timeline ambiguity-priority regressions, expanded
  STFT invalid-frame/window tests. Local GCC and Clang -Werror and Clang
  ASan/UBSan: 75/75 (52 FFT/STFT, 23 Coordinates), real FFTW3f via temporary
  ABI header and test assertion adapter; not full CTest. git diff --check PASS.
  No changes to analyzer settings, thresholds or suppressions. Analyzer
  executables and official development headers unavailable in this environment;
  exact Lizard metrics, formatting and repeat Full CI pending publication.

- Repeat Full CI adc2a299921b49e6be2b1508bd873673, HEAD
  5342f66d157a243f0568038547283320ea43031b, worker hatuncevk, FAIL:
  GCC/Clang stages PASS, clang-tidy PASS, one format diagnostic and nine
  Cppcheck diagnostics. Later stages not reached. Verified actual array
  bounds (131, 160, 96 samples); changed affected test fixtures to explicitly
  sized vectors, preserved independent byte-for-byte file rereading via
  stream comparison, simplified phase endpoint expression and real spectrum
  output write, used ranges::fill and fixed remaining format diagnostic.
  No analyzer configuration changes or new suppressions. User requires
  separate approval for analyzer settings changes (recorded in AGENTS.md).
  Local GCC/Clang -Werror and Clang ASan/UBSan each PASS 51/51 with real FFTW3f
  and temporary ABI/assert adapter; git diff --check PASS. Actual static
  analyzer tools unavailable locally; Full CI still required, not submitted
  in this increment. Published master pointer and local base HEAD matched.

- Full CI 6925efac80364023947bc58e09953dde, HEAD
  534e704928e8c259f3676b12d2152b7375069e0d, worker hatuncevk, FAIL:
  GCC/Clang stages PASS (147 registered tests, permission test skipped in CI);
  format reported 72 diagnostics, tidy 15 unique diagnostics. Later stages
  not reached. Applied exact CI formatting patch, explicit uint8_t enums,
  const-reference synchronous stop tokens, named SpectrumDimensions and
  StftDimensions, named test arguments and widened signed bin arithmetic.
  Integral DC index preserved before floating conversion; two deliberately
  invalid enum tests retained with narrowly scoped NOLINTNEXTLINE and comment.
  No changes to global analyzer settings. Local GCC/Clang -Werror and
  Clang ASan/UBSan each PASS 51/51 with real FFTW3f and temporary ABI/assert
  adapter. git diff --check PASS; format/tidy binaries unavailable locally,
  exact formatting of new edits and all static checks require repeat Full CI.
  GDI pull confirmed previous published HEAD before commit. FFT/STFT remains
  open until successful Full CI.

- Восьмой инкремент FFT/STFT: по согласованию реализован SelectionFft Core
  (ADR-053) до Cache/Scheduler. Синхронный API принимает временной PhysicalRoi,
  проверяет snapshot, источник, покрытие одного сегмента, размеры M/N,
  нормировку и payload budget до чтения; использует существующие Window,
  FftContext и SpectrumResult. Читает ровно ROI, явно зануляет хвост workspace,
  не меняет исходные IQ, проверяет отмену и передаёт ошибки IO. ROI с band
  отклоняется (это не фильтр); UI/частотное ограничение отображления, фазовые
  результаты, экспорт и общий бюджет scheduler остаются отдельными задачами.
  Тест примитивов на реальном mmap-файле переведён на новый API, добавлены
  три интеграционных сценария: границы/ошибки/бюджет, доступность/отмена/
  владение нечётным комплексным спектром, IO failure после snapshot и точный
  диапазон чтения. Всего 51 сценарий FFT/STFT PASS GCC и Clang -Werror,
  Clang ASan/UBSan; повторный запуск каждого бинарника exit=0. Реальная
  libfftw3f.so.3 через временный ABI header и assert-адаптер, не полный CTest.
  Full CI ещё не запущен. GDI pull подтвердил опубликованный HEAD
  15c761dcab1e05f8e817c264aed07278ff070cd0 (receipt
  654977b8b09e4ce483243c607a890951).

- Интеграционная ревизия FFT/STFT (ADR-020/022/025/041/050/053):
  добавлены восемь GoogleTest сценариев в tests/integration, подключены
  к iqscope_tests; всего 48 FFT/STFT сценариев. Реальный mmap reader CF32_LE
  на синтетических файлах: FSK с проверкой частот/времени и побайтовой
  неизменности файла, короткий пакет в sparse gap, chirp с проверкой
  траектории и совпадением последовательных/параллельных/обратно
  упорядоченных перекрывающихся блоков, смена Fs/RF и запрет перехода
  между смежными сегментами, разреженный файл 40 GiB с индексом >2^32,
  интеграл PSD известной мощности псевдослучайных IQ для всех пяти окон,
  NaN/Inf не превращаются в тишину, Selection FFT primitives (M/N,
  амплитуда и реальный ROI, неизменность файла).
  Все 48 сценариев локально PASS GCC и Clang с -Werror и Clang ASan/UBSan
  (реальная libfftw3f.so.3, временные ABI-объявления и assert-адаптер).
  Ревизия контрактов выполнена, производственный код не изменён. Только
  CF32_LE поддерживается в текущем IO (ADR-008); остальные форматы позже.
  Публичная Selection FFT, фазовые результаты и обычный IQ-экспорт не
  реализованы: проверены совместимые примитивы, не функциональная приёмка
  ADR-051–053. Общий ресурсный бюджет, кеш/worker pool, stale results,
  агрегация/LOD и привязка опоры dBFS к источнику остаются отдельными этапами.
  Практическая приёмка на пользовательской записи GQRX/LoRa ещё не выполнена.
  Full CI (включая реальные GoogleTest/FFTW headers, format, tidy, Cppcheck,
  Lizard, ASan/UBSan и TSan) не запущен; требуется для закрытия FFT/STFT Core.
  GDI pull подтвердил HEAD 9b4c5a858da4be7410ce941993047f7912283c6f,
  receipt 84da722ff38840408033c6464c782070 опубликован.

- Шестой инкремент FFT/STFT (ADR-041): StftEngine/StftBlock, синхронное
  вычисление полного диапазона кадров одного сегмента через IIqDataSource,
  FftContext и Window. Один владеющий центрированный frame-major массив,
  общий физический контекст, бюджет payload, отмена/ошибка IO отклоняют
  блок целиком. Семь локальных сценариев PASS GCC/Clang -Werror и
  ASan/UBSan (реальная FFTW3f, временные ABI-объявления и assert-адаптер).
  Проверены независимый DFT, разбивка блоков, PSD, sparse coverage,
  недоступность, границы сегментов и неизменность IQ. Full CI ещё нужен.
  Базовый HEAD 2a3f041edce15764156ff01bf5aef75ec11d8680 опубликован
  (receipt 14456c207d42470cad9ffb8653c1e8e2). Следующий этап —
  интеграционные проверки и full CI; Selection FFT остаётся отдельной операцией.

- Пятый инкремент FFT/STFT (ADR-041): StftGrid с origin=начало
  сегмента, M=N, произвольным положительным H, включая H>M. Только полные
  окна, точные центры и полуоткрытые диапазоны индексов кадров. O(1)
  intersecting/containedIn без аллокаций: запрос не обрезает окно и не
  сдвигает сетку, доступность данных учитывается отдельно. Проверены
  uint64_t пределы, короткие сегменты, хвосты, sparse gaps и перебор
  малых сеток с эталонной проверкой. Семь сценариев локально PASS
  GCC/Clang -Werror и ASan/UBSan через assert-адаптер; full CI ещё нужен.
  Checkout восстановлен из опубликованного HEAD
  f62a28a518b9a178eea8d4cafab1b4a46051b024 (receipt
  ec842f66ce9841c7abd26d8872d4895f). Далее STFT Engine и StftBlock.

- Четвёртый инкремент FFT/STFT (ADR-041): FrequencyGrid и общий
  nativeBinIndex для чётных/нечётных N, физические baseband/RF координаты
  через Coordinates Core; RF отсутствует при неизвестном центре.
  SpectrumResult владеет одним центрированным массивом (необработанные
  комплексные DFT коэффициенты или линейная вещественная величина),
  хранит SourceId/SegmentId, реальный диапазон, точный центр, частотную
  сетку, тип и характеристики окна. Проверены границы сегмента и бюджет
  payload. Фазовый owning result, STFT блоки и кеш ещё не реализованы.
  Шесть новых тестовых сценариев; все 26 FFT сценариев локально PASS
  GCC/Clang -Werror и ASan/UBSan с libfftw3f.so.3 через временный
  ABI-header и assert-адаптер; официальный full CI ещё нужен.
  GDI pull подтвердил 2640f46303a6057028f5ed90564b12f4d63f896c
  (receipt cc3e9541660a4743bac60a43e5b35fe5). Далее STFT Grid.

- Третий инкремент FFT/STFT (ADR-022/041): SpectrumScale, когерентная
  амплитуда/TonePower, двусторонняя PSD, ENBW Hz и FFT bins, явная опора
  dB без floor, фазовый примитив центра M с порогом и маской (ADR-051).
  Запись в предоставленный буфер с центрированием чётных/нечётных N,
  без промежуточных массивов. NaN для невалидных/непредставимых бинов.
  Семь GoogleTest сценариев: все пять окон и padding, интеграл PSD,
  порядок бинов, фаза/маска, границы и dB. Локально GCC/Clang -Werror
  и ASan/UBSan 7/7 PASS через временные ABI-объявления и assert-адаптер
  с настоящей libfftw3f.so.3; официальный full CI ещё нужен. GDI pull
  подтвердил 9948f8692716fed810b7238e9bad88962adcb3ff (receipt
  6c8b9afe099b45e7ba715965224d6099). Далее физическая частотная сетка,
  общий контракт индексирования и владеющие результаты; STFT и кеш позже.

- Второй инкремент FFT/STFT (ADR-022): Window, пять периодических окон,
  единый генератор коэффициентов float с расчётом S1/S2, coherent gain
  и ENBW (в бинах реального окна M) по фактическим коэффициентам в double.
  M=1 — единичное окно для всех типов; M=0, неизвестный тип и превышение
  бюджета отклоняются. Коэффициенты переиспользуются без пересчёта;
  FFTW, исходные IQ и GUI не затронуты. Шесть GoogleTest сценариев,
  локально через assert-адаптер GCC/Clang -Werror и ASan/UBSan 6/6 PASS.
  Полный CI и статический анализ ещё нужны. GDI pull подтвердил предыдущий
  backend 57c46d4e76aec3d9b4a7068bb53be64ad26d1516 (receipt
  9b04131bfcd74b10a69e5932f5a4ce57). Далее спектральные представления,
  нормировка, частотная сетка и центрирование.

- Первый инкремент FFT/STFT (ADR-020): FftPlanManager и FftContext,
  RAII выровненных CF32-буферов, shared live plans (forward/out-of-place
  ESTIMATE), process-wide planner mutex и new-array execute без общей
  блокировки вычислений. Проверка N и бюджета двух рабочих буферов;
  общий бюджет планов/контекстов и пул — позже в Cache/Scheduler.
  Входной workspace заполняет вызывающий код, выход — borrowed native-order
  span до следующего execute. Семь GoogleTest сценариев добавлены.
  Локально GCC/Clang -Werror и Clang ASan/UBSan: 7/7 через временные
  ABI-объявления FFTW и assert-адаптер с установленной libfftw3f.so.3;
  официальные headers, GoogleTest и анализаторы отсутствуют, full CI нужен.
  Следующий инкремент — оконные функции и их характеристики.
  Предыдущий receipt bb3dfca39d77451bb6db962934d5df39 PUBLISHED,
  GDI pull подтвердил 05d19d7fa5e202eb623be29e5febed0fe08aa379.

- Full CI `fda1b9b15f5f47ecbe4d0d013ae3405c`, HEAD
  `f9e047175cde8b5f3c06a8bac417ec9b06dbb7b5`, worker hatuncevk — PASS,
  exit 0. SHA-256 пакета и артефактов проверены. GCC/Clang по 96/96,
  ASan/UBSan и TSan по 68/68; профиль full завершён успешно.
  Физический Coordinates Core и общий CI закрыты; View Coordinates позже.
  Публикация receipt `2fc29839543b474ba641f25b3dd49284` подтверждена,
  GDI pull совпал с локальным HEAD. Следующий этап — FFT/STFT после
  завершённого согласования всех семи вопросов FFT/STFT.

- Архитектурное обсуждение FFT/STFT: согласованы вопросы 1–5, включая
  new-array execute, внешний параллелизм и ESTIMATE без wisdom. Уточнены
  ADR-020/022/041 и ROADMAP; исходники не изменены. Дополнительно
  согласованы H>M, только полные окна регулярной STFT, явный padding
  Selection FFT и пять инвариантов исходных IQ/ROI/экспорта (ADR-041/053).
  Вопрос 7 согласован: типизированные владеющие неизменяемые результаты,
  временные read-only views, frame-major блоки, физические метаданные и
  покрытие, native backend/centered result для любого N, объединённая
  конверсия и перестановка бинов (ADR-020/041). Все 7 вопросов закрыты.
  Советы ревью не считать автоматически утверждёнными. CI `32f6b09df1a24fd78e40c6e16ac2d420`
  запрошен для `7df0d907e748e779b34569c7054a713a99e99354`, full,
  hatuncevk — FAIL: GCC/Clang по 96/96, clang-format и clang-tidy PASS;
  Cppcheck — две диагностики knownConditionTrueFalse в SampleCoordinatesTest;
  Lizard и sanitizers не выполнены. Тесты теперь сравнивают optional с
  точными ожидаемыми ByteOffset и отдельно проверяют обратное преобразование
  без разыменования optional или избыточных условий. Производственный код
  и правила анализаторов не изменены. Пять сценариев SampleCoordinates
  локально через assert-адаптер GCC/Clang -Werror и ASan/UBSan PASS;
  GoogleTest и анализаторы локально недоступны, повторный full CI необходим.

- CI `600ceea81b3d494483f1254dba946dfd` на `93f97e2`: GCC/Clang
  96/96 на каждом, format — замечания, tidy — шесть ошибок; затем
  инфраструктурный сбой DNS. Исправлены явные проверки optional и
  невыбрасывающий доступ к variant через get_if; применён точный diff
  clang-format из CI для десяти файлов. Все 22 сценария Coordinates
  выполнены локально через assert-адаптер GCC/Clang -Werror и ASan/UBSan.
  Повторная проверка clang-format, clang-tidy и полный CI необходимы;
  локально инструменты недоступны. Архитектурные контракты не изменены.

- `f9fa944` опубликован (receipt `da3d34a23d42443d96493e2c8c27a953`),
  GDI pull подтвердил HEAD. Четвёртый инкремент Coordinates: PhysicalRoi
  с SourceId, SampleRange и необязательной baseband/RF-полосой; отдельные
  статусы покрытия отсчётов и частоты, без чтения IQ, аллокаций и clipping.
  Шесть GoogleTest добавлены; их сценарии локально выполнены через временный
  assert-адаптер (не GoogleTest) GCC/Clang -Werror и ASan/UBSan PASS.
  Полный CI ожидается. View Coordinates и GUI не затронуты.

- `d956195` опубликован (receipt `276a04b5f60847c79e542148e0aa022a`),
  GDI pull подтвердил HEAD. Третий инкремент Coordinates: BasebandFrequency,
  RfFrequency, VirtualFrequency, виртуальный сдвиг, полуоткрытые записанные
  полосы и отсутствие RF при неизвестном center. Binary64 с явной оговоркой
  о точности; исходные маркеры не пересчитываются через отображение.
  Пять GoogleTest добавлены; standalone GCC/Clang -Werror и ASan/UBSan PASS,
  по 100000 проверок обратных преобразований (center до ±6 GHz, baseband
  до ±1 MHz, допуск 1e-6 Hz). Полный CI не запускался. Далее физический ROI.

- `281ca64` опубликован (receipt `f6dabd2968614ebabf44181708762d97`),
  GDI pull подтвердил HEAD. Второй инкремент Coordinates: RelativeTime,
  UtcTime, точная рациональная длительность для binary64 Fs, округление
  ns с ties-up, обратный поиск по целым отсчётам, неизвестное время,
  gaps, неоднозначность и доступность snapshot без сдвига опоры.
  Шесть GoogleTest добавлены; standalone GCC/Clang -Werror и ASan/UBSan
  PASS, 12000 сравнений на каждую сборку с Python Fraction, обратный
  поиск проверен перебором. Полный CI не запускался. Частоты и ROI далее.

- Опубликован `9675232` (receipt `ea25536a410f41b7be1d85063d790ffe`),
  GDI pull подтвердил базу. CI `2fbe0e9efc4e49cbb23f885f3fddd338` на
  `5f70c8f` — PASS. Начат Coordinates Core: ByteOffset, проверяемые
  преобразования CF32LE и точный центр окна внутри сегмента, пять GoogleTest.
  Время, частоты и ROI — следующие инкременты; экранные координаты отложены.
  AGENTS требует полного Receipt ID в отчёте push. Standalone smoke GCC/Clang
  с -Werror и ASan/UBSan PASS; GoogleTest и полный CI ещё не выполнены.

- `5705ad4` опубликован (receipt `84318882d4e74cddadc4816e54d0b691`).
- CI `140dc62b60bb4323ac0696eac8b2c266` на `5705ad4a` — PASS.
- Уточнён ADR-050: приборы и вычисления независимы от будущей GUI-компоновки.
  Реализованы Qt message bridge с RAII, восстановлением handler и защитой
  lifetime, а также QSettings
  для startup config и повторного применения уровней, два GoogleTest.
  Локальные Qt6/FFTW3f/spdlog отсутствуют; сборка и тесты требуют GDI CI.
  Процессный shutdown ADR-005, замеры и UI настроек остаются открытыми.
- Пользователь утвердил уточнения ADR-009/010/037/040/047/049/050 без
  ADR-054 и расширения MVP: Overview/Navigator/Detail — вариант компоновки,
  ROI независим от viewport, один прямоугольник охватывает весь записанный
  FHSS-коридор, будущий DSP/демодуляция получает фиксированный снимок и
  исходные IQ. Проверка удобства на ЛЧМ, LoRa и синтетическом FHSS в рамках
  существующих операций Viewer. Синхронизированы REQUIREMENTS/ROADMAP/AGENTS;
  не реализованы новые панели, обработка или демодуляция.

- `ed89a37` опубликован (receipt `56a1fa8b4a6b4179946263a5cf74dbcc`).
  CI `7a7b4fb1225a4fd7bc122143edccbd5e` — FAIL, exit 1: GCC/Clang
  71/72 (один прежний skip по UID), новые тесты логирования прошли,
  tidy PASS. Format: 28 неблокирующих диагностик; применён точный CI diff.
  Cppcheck: danglingLifetime в TempLogDirectory при присваивании char*
  владеющему filesystem::path; явное создание path по образцу RawIqFileTest.
  Две диагностики unusedScopedObject в EXPECT_THROW: явное намеренное
  отбрасывание результата. Правила анализа не ослаблены; повторный CI
  необходим, Lizard/ASan/UBSan/TSan этим прогоном не подтверждены.
  Архив и SHA256 артефактов сверены с CI-планом. Локальный standalone
  smoke исправленных выражений и LogQueue: GCC/Clang -Werror,
  ASan/UBSan PASS; Cppcheck и полный backend локально недоступны.

- `8dca24c` опубликован, receipt `d55236b114614847b7118693de5970e3`;
  checkout подтверждён перед работой. Второй инкремент ADR-026: Qt-free Logger
  (явное владение, pimpl), worker очереди, spdlog rotating file 10 MiB/5,
  XDG path, stderr fallback/mirror, синхронные ERROR/CRITICAL с flush,
  счётчики ошибок, periodic loss report/flush, остановка без drain. Шесть
  GoogleTest добавлены, в т.ч. /dev/full и ротация. Повторный standalone
  queue/record smoke GCC/Clang -Werror и ASan/UBSan PASS (100 итераций).
  Backend не компилировался локально: FFTW3f/spdlog/GTest отсутствуют,
  DNS загрузки spdlog недоступен. Полный CI обязателен перед Qt bridge;
  настройка lifetime/ограниченного выхода и замеры ещё открыты.

- `7c5a5a6` опубликован, receipt `1bc644630a0148a7a20fb739d33ccd98`.
  CI `d835c6735d4c4ecda366f0adc2d3f947` — PASS: GCC/Clang 57/58 (один
  skip по UID), core ASan/UBSan и TSan по 32/32; все шесть новых IO тестов
  прошли. Clang-tidy/Cppcheck/Lizard PASS, clang-format — неблокирующие
  23 диагностики в двух файлах; применены оба hunks точного CI diff.
- Начат ADR-026: фиксированный ring логов, try-lock на producer path,
  резерв INFO/WARN, счётчики потерь/обрезки/отброшенного backlog, runtime
  фильтры и отдельный результат Bypass для ERROR/CRITICAL. Восемь GoogleTest
  добавлены; standalone smoke под GCC/Clang -Werror и ASan/UBSan прошёл
  (100 конкурентных прогонов по 2000 попыток на каждую сборку).
  Локально отсутствуют Qt, FFTW, spdlog, GoogleTest и анализаторы; нужен CI
  для новых тестов, затем spdlog backend, аварийный путь и Qt bridge.
  ADR-026 не считается завершённым. См. docs/LOGGING.md.

- Согласующая редакция `9a1b771` опубликована (receipt
  `4339259711bc4bb7b72ff433c523c328`). Новый полный CI
  `51aeedad47e84b1cac7c261d21d26b4a` на `9a1b771` — PASS: GCC/Clang
  51/52 (один skip по правам UID), core ASan/UBSan и TSan по 26/26,
  format/tidy/Cppcheck/Lizard PASS. Проверены архив и артефакты GDI;
  предыдущий job `716d96d7` не использован для этой приёмки.
- Локальный checkout `9a1b771` сохранён и чист до правок. Добавлены
  минимальный динамический тестовый источник и шесть GoogleTest: растущая
  публикация, вытеснение, gaps и смена Fs, lease после уничтожения источника,
  отмена, монотонность публикации и параллельные чтения. Production API не
  менялся. Независимый smoke GCC/Clang с -Werror и ASan/UBSan прошёл;
  GoogleTest/TSan/статические анализаторы этого инкремента ещё не запускались
  (SDK/инструменты отсутствуют локально). Требуется новый GDI CI, затем
  логирование ADR-026 и Coordinates. Реальные SDR/FIR не реализуются.

- Пользователь уточнил объём MVP: ADR-051–053 остаются утверждёнными
  архитектурными расширениями после базового Viewer, а не обязательной
  реализацией первой очереди. Согласующая редакция ADR-031/049/050 и
  зависимых ADR закрепила семантику источника/валидности, Coordinates,
  комплексной FFT, ключей, общего контекста анализа, STFT Frame / Selection
  FFT / Interval Statistics и Linked Viewport / Selection Detail.
  REQUIREMENTS, ROADMAP и AGENTS согласованы; критерии приёмки расширений
  перенесены после MVP без удаления требований. Код не изменён, ADR-054
  не создан. Checkout восстановлен из опубликованного `d0a1b6f` (ADR-053).
  CI `716d96d70e314e65941256b222690ea7` на `8328488` ещё не проверен.
  Следующее действие разработки — проверить этот CI и завершать IO.

Ниже — исторические записи; первоначальное включение ADR-051–053 в MVP
заменено редакцией 2026-12-10.

- Пользователь утвердил ADR-053: отдельная Spectrum-панель выделенного
  мышью интервала, FFT/Average/Max Hold/Min Hold/Welch PSD/Phase Spectrum,
  независимые параметры, Original/Filtered IQ, точные линейные агрегаты,
  coverage, ограниченная память и отмена. Обновлены ARCHITECTURE,
  REQUIREMENTS, ROADMAP, AGENTS и DoD. Реализация предстоит; новые
  зависимости и функции второй очереди не добавлены. ADR-052 (`b44c16a`)
  опубликован; GDI receipt `793cfe808489422eb82321486458954c` применён.
  Ранее отправленный CI `716d96d70e314e65941256b222690ea7` пока не проверен.

- Пользователь утвердил ADR-052: offline осциллограф выделенного канала,
  NCO + линейно-фазовый FIR при исходной Fs, Original/Filtered IQ, все
  временные и спектральные представления. Обновлены ARCHITECTURE,
  REQUIREMENTS, ROADMAP, AGENTS и DoD. Реализация предстоит; общий DSP,
  resampling, экспорт, SDR и демодуляция остаются во второй очереди.
  ADR-051 (`1c72029`) опубликован, квитанция GDI `aa39a3c7dac14d11be84cb0be4321399`
  применена. Результат CI `716d96d70e314e65941256b222690ea7` пока не проверен.

- Пользователь утвердил ADR-051: фазовый спектр/STFT, мгновенная и
  развёрнутая фаза, мгновенная частота в первой очереди. Обновлены
  ARCHITECTURE, REQUIREMENTS, ROADMAP и AGENTS, расширен DoD.
  Это изменение документации, а не реализация. FIR-выделение полосы
  для осциллографа утверждено позднее ADR-052. CI `716d96d70e314e65941256b222690ea7`
  на `8328488` отправлен; результат пока не проверен.

- `3488f76` (store) опубликован GDI, request
  `3d082df9858a4c349fc785bbd9d9064c`. Общий CI трёх Qt-инкрементов,
  job `707a956ce8b34d499dcd7d523f15d5c0`: GCC/Clang сборки PASS,
  по 51 успешному тесту из 52, один штатно пропущен (права процесса
  позволяют запись в read-only каталог). clang-format: 8 файлов;
  clang-tidy FAIL на implicit widening лимита SidecarFile и const bytes,
  препятствующем move. Последующие Cppcheck/Lizard/sanitizers не выполнены.
  Применены 15 hunks из точного diff CI, лимит вычисляется в long long,
  локальный QByteArray при возврате не const. Проверки не отключены.
  GCC/Clang syntax Qt-free IO с -Werror и повторный запуск ранее собранных
  дифференциальных регрессий (GCC, Clang, ASan/UBSan) прошли.
  Qt SDK локально отсутствует; повторный полный CI обязателен, сценарий
  отказа записи ещё нужно выполнить под непривилегированным пользователем.

- `7e9689a` (SidecarFile) подтверждён GDI `PUBLISHED`, request
  `726f2f9c6a5d4cc9aa8a4350e7bca0e5`. Добавлен `RecordingMetadataStore`:
  один владелец, явное создание только отсутствующего sidecar, value snapshot,
  раздельные обновления recording/view/markers/annotations, dirty state,
  QSaveFile без direct-write fallback. Перед записью проверяются размер raw
  и прежние байты sidecar; внешняя конкуренция не поддерживается (это не CAS).
  Отказы не сбрасывают dirty. Добавлены 9 GoogleTest, включая тест отказа
  записи в read-only каталог (может пропускаться под привилегированным UID).
  Qt SDK здесь отсутствует; кодек, loader и store требуют общего GDI CI.
  GUI autosave, typed view/markers и интеграция с RecordingSession предстоят.

- `c4dccbd` (JSON codec) подтверждён GDI `PUBLISHED`, request
  `443c8fe13a4c4fc2ad3f6ead0122ea01`. По согласованию с пользователем
  отложен отдельный CI кодека до завершения ещё 1–2 связанных инкрементов.
  Добавлены read-only `SidecarFile` и 8 GoogleTest: проверка размера raw,
  complete samples/trailing bytes, типизированные ошибки, лимит JSON 16 MiB,
  отсутствие изменений в raw/sidecar. Qt SDK недоступен; новые Qt-кодек
  и loader не компилировались локально, оба требуют общей проверки GDI CI.
  Следующий инкремент — session-owned store и атомарный QSaveFile;
  до CI не считать новые модули проверенными.

- Полный GDI CI `0ae22346b12f4a1293c5c11667e2e56d` на `f072083` — PASS:
  GCC/Clang по 27/27, ASan/UBSan и TSan по 26/26; clang-format, clang-tidy,
  Cppcheck и Lizard без замечаний. TSan worker восстановлен оператором.
  Следующий инкремент: Qt app JSON codec Sidecar v1, проверка типов/версии,
  дубликатов ключей, layout, сохранение расширений по стабильным ID,
  отдельная диагностика view. Добавлены 8 GoogleTest в GUI-enabled target.
  Локально GCC/Clang проверили syntax всех Qt-free IO translation units
  с -Werror; Qt SDK, GoogleTest и анализаторы отсутствуют, компиляция codec
  и выполнение его тестов пока не подтверждены. Файловая загрузка, проверка
  размера IQ и QSaveFile/MetadataStore остаются следующими инкрементами.

- На момент начала реализации ADR-001–050 утверждены; первая очередь — offline Viewer. Каркас сборки,
  семь presets, минимальное Qt-окно, Qt-free core и smoke-тесты опубликованы
  (`ec548e7`, PUBLISHED). Графические функции Viewer ещё не реализованы.
- GDI CI подтверждён проверенными результатами: job `8f79e720ea424f67bb7abb1cf77081c6`
  упал до checkout (`bash: ci/run_local_ci.sh: No such file or directory`, 127).
  Коммит `5963f45` (PUBLISHED) добавил checkout; job
  `baa70b02510c484995a101310c771de3` прошёл checkout, запустил сценарий CI,
  остановился на environment из-за отсутствующих SDK и инструментов (exit 1).
- GDI job `f72b69d431e14eef9525d3b5db9ec78f` на `894216d` прошёл checkout,
  установку зависимостей в контейнере и сборки GCC/Clang, по 4 из 4 тестов
  в каждой. Результат FAIL опубликован после нарушений clang-format.
- Полный GDI CI на `1253751` прошёл, job `e000e4bfe5554b1b9862652651919037`,
  PASS опубликован. В образе `iqscope-ci:2` уже есть зависимости. GCC и Clang
  прошли по 4 из 4 тестов, ASan/UBSan и отдельный Clang TSan — по 3 из 3.
  `clang-tidy`, Cppcheck и Lizard прошли, `clang-format` выдал неблокирующее
  предупреждение. Настройка образа и профиля TSan описана в docs/GDI_CI.md.

- Первый IO-инкремент на базе `9e2cd4e`: добавлены `IIqDataSource`,
  `SampleBlock`, `SourceSnapshot`, `SignalSegment`, `openRawIqFile`.
  CF32_LE читается из read-only mmap с декодированием байтов без type punning;
  lease сохраняет mapping после уничтожения источника. Пустые файлы, неполный
  хвост, NaN/Inf, типизированные ошибки диапазона и отмена описаны в docs/IO.md.
  Добавлены 9 GoogleTest; job `2e5a47746d4f4afa8673545bc26cf6d5` на
  `8153bde` прошёл GCC/Clang (по 13/13 тестов), остановился на clang-tidy.
  Исправлены три диагностики: базовый тип обоих enum — uint8_t, Mapping
  принимает FileDescriptor по ссылке вместо int. Форматирование поправлено
  вручную по отчёту, требуется повторная проверка clang-format. После правок
  повторный независимый тест IO прошёл под GCC/Clang с -Werror и Clang
  ASan/UBSan (sparse 40 ГиБ, параллельные чтения, EOF, NaN/Inf, отмена, lease).
  Независимый
  локальный smoke-test с реальными mmap/файлами прошёл под GCC, Clang и
  Clang ASan/UBSan, в том числе sparse 40 ГиБ, индекс 5 368 709 120,
  одновременные чтения и доступ после уничтожения источника. Локальные
  компиляторы приняли IO с -Werror; Qt/FFTW/GTest и статанализ здесь недоступны.
  GQRX filename hints, sidecar, динамические тестовые источники и полный
  logging ещё открыты; этап 2 не закрыт.

- GDI CI `f28f7510b3a24bdcaa8dd3f8553302bb` на `6cce70b` и
  `ef4a8ac6528d430c8e40ba8ea4dda4a4` на `ffeb5fa`: GCC/Clang по 13/13,
  clang-tidy PASS, одна неблокирующая диагностика формата, Cppcheck FAIL.
  Новый вывод unified diff применён к RawIqFile.hpp. По отчёту локального
  агента, в образе iqscope-ci:2 Cppcheck 2.13.0 ошибочно моделирует
  shared_ptr::get как void*, а TEST требует --library=googletest.
  Внесены отдельный типизированный указатель, явное создание filesystem::path
  в тесте (устраняет последующую ложную danglingLifetime) и модель GoogleTest
  в CI. По отчёту оператора, вместе эти правки на временной копии ffeb5fa
  дали Cppcheck exit 0 и 13/13 тестов на GCC/Clang. Проверки не отключены.
  Полный GDI CI на `0d212b0`, job `bf0c7f3c068f43bca1904118a73c989b`,
  PASS, exit 0. GCC/Clang по 13/13, ASan/UBSan и TSan по 12/12;
  clang-format без замечаний, clang-tidy, Cppcheck и Lizard PASS.
  SHA-256 архива и артефактов проверены. Первый инкремент IO прошёл CI.

- Следующий IO-инкремент: `GqrxFilenameHints` / `parseGqrxFilename`.
  Qt-free парсер известного raw-имени, Hz, строгая валидация полей и
  календаря, отсутствие автоматического подтверждения формата или UTC.
  Результат отделён от RecordingMetadata; ручные параметры приоритетны.
  Добавлены 7 GoogleTest (6 парсер, 1 интеграция с reader).
  Независимый smoke-test парсера (4 валидных + 25 невалидных примеров),
  регрессия mmap со sparse 40 ГиБ прошли GCC/Clang с -Werror и ASan/UBSan.
  На `01a9987` добавлены явные guards optional в GoogleTest, устраняющие
  `bugprone-unchecked-optional-access`. CI прошёл по подтверждению
  пользователя; архив результата агентом не получен. Ручной GUI-импорт,
  динамические источники и logging ещё предстоят. См. docs/IO.md.

- Sidecar v1, первый инкремент: docs/SIDECAR.md, `SidecarRecording`,
  `RecordingGap`, `validateSidecarRecording`, строгие десятичные uint64/int64
  строки. Плотные физические диапазоны raw, отдельные разрывы с неизвестной
  длительностью, уникальные ID, валидные параметры, 7 новых GoogleTest.
  Независимый smoke-test layout и числовых границ прошёл GCC/Clang
  с -Werror и Clang ASan/UBSan; JSON-пример проверен стандартным Python
  json.loads. Полный GoogleTest, статанализ и TSan ожидают GDI CI.
  JSON codec/сохранение и typed view/markers ещё не реализованы.

- GDI CI на `d64e61c`, job `2978fafe326d4e34b97ed595ae209002`:
  GCC и Clang по 27/27, ASan/UBSan 26/26, clang-tidy и Cppcheck PASS.
  Общий FAIL: контейнер TSan не создан из-за отсутствующего seccomp-файла
  worker. Оператор обновил workflow и документацию в `d75b4d1`;
  повторный TSan ещё требуется. Применены пять hunks точного diff
  clang-format в трёх тестовых файлах. По замечанию Lizard (CCN 12)
  выделена проверка диапазона отдельного сегмента в validSegmentRange.
  Дифференциальная регрессия со старым валидатором: 100 000 layout с
  фиксированным seed, все пять LayoutError outcomes, совпадение под
  GCC/Clang и ASan/UBSan; все IO translation units с -Werror.
  Полный CI после правок ещё не выполнен, включая повторные Lizard и
  clang-format. Конфигурация TSan оператора сохранена без изменений.

## История проектирования

Создан каркас репозитория и добавлены рекомендации расширений VS Code.
На начальном этапе архитектура MVP была согласована частично: утверждена независимость вычислительного ядра от Qt (ADR-001 в docs/ARCHITECTURE.md), модульный монолит (ADR-002), ациклические зависимости модулей (ADR-003), одна открытая запись с перспективой вкладок (ADR-004), RAII, единый worker pool и быстрый выход без ожидания фоновых вычислений (ADR-005), полный read-only mmap с возможностью перехода на оконный (ADR-006), диапазонный read-only RAII SampleBlock с zero-copy при возможности (ADR-007), импорт GQRX CF32_LE с необязательной центральной частотой и дальнейшим обязательным IQ Format Inspector (ADR-008), навигация waterfall по всей записи с переходами к началу и концу, утверждены обе ориентации спектрограммы в MVP и схема управления мышью/клавиатурой (ADR-009), поворот синхронных панелей и обязательные измерительные инструменты (ADR-010; жесты и точность ещё согласуются), а также принципы качества кода в AGENTS.md. Остальные архитектурные решения открыты. Исходники приложения, сборка и измерения
производительности пока отсутствуют.

Первый практический сценарий — запись GQRX около 11 с, 2,5 MS/s, центр
469,4 МГц. LoRa SF7/BW500 на 470,0 МГц занимает примерно +350…+850 кГц
относительно центра. Символ длится 256 мкс. Предполагаемый формат —
interleaved complex float32, его ещё нужно подтвердить по записи.
Просмотр должен помочь сравнить спектральную энергию участков разной амплитуды.
Причина различий пока не установлена.

Документация: согласованные требования сведены в docs/REQUIREMENTS.md;
архитектурные решения — в docs/ARCHITECTURE.md. Имена основных Markdown-документов
приведены к UPPERCASE (расширение .md сохранено).

ADR-011: утверждены ленивые спектральные тайлы, ограниченный кэш и prefetch N соседних тайлов с каждой стороны видимой области; приоритет видимых тайлов. Размеры тайлов, LOD и лимиты ещё согласуются.

ADR-012: утверждены полночастотные временные тайлы со всеми FFT bins каждого кадра. Размер тайла и бюджет памяти утверждены в ADR-013.

ADR-013: утверждены настраиваемые целевой размер тайла 1 МиБ, CPU/GPU-кэши 256/128 МиБ и двусторонний prefetch N=2. Политика вытеснения утверждена в ADR-014; ключи и LOD ещё согласуются.

ADR-014: утверждены RAM LRU с pinning и независимым GPU-кэшем в MVP, приостановка prefetch при исчерпании бюджета; сменный mmap-файловый backend с дисковым лимитом и настраиваемым каталогом обязателен после MVP. Адаптация к системному давлению на память — позднее.

ADR-015: утверждены составные ключи тайлов, сосуществование конфигураций FFT в общем ограниченном LRU и переиспользование без полной очистки при переключении. LOD ещё согласуется.

ADR-016: утверждён независимый потоковый тракт демодуляции исходных IQ всей записи или выделенной области; реализация после MVP. Политика LOD спектрограммы утверждена в ADR-017.

ADR-017: утверждён прогрессивный LOD с приблизительным обзором, точной детализацией видимой области и полным анализом по запросу; max-hold, явное обозначение полноты, отмена и прогресс. Реализация ещё не начата.

ADR-018: утверждён многоуровневый Min/Max LOD огибающей и I/Q, экстремумы, сумма |IQ|² и число отсчётов, отдельный ограниченный кэш и исходные отсчёты при приближении. Реализация ещё не начата.

ADR-019: утверждён единый ограниченный QThreadPool с приоритетной очередью, кооперативной отменой, дедупликацией, порционным выполнением и защитой пользовательского анализа от starvation. Реализация ещё не начата.

ADR-020: утверждены переиспользуемые ограниченные FFTW-контексты workers, ленивое планирование FFTW_ESTIMATE, сериализация управления планами, параллельное выполнение и RAII-буферы. Реализация ещё не начата.

ADR-021: утверждена GPU-отрисовка OpenGL 3.3 Core с GL_R32F, LUT и шейдерными dB/яркостью/диапазоном, независимый GPU-кэш и ограниченная загрузка текстур за кадр. Реализация ещё не начата.

ADR-022: утверждена нормализация спектральной мощности, линейное хранение float32 и измерения амплитуды, PSD и мощности канала; реализация ещё не начата.

ADR-023: утверждён виртуальный частотный сдвиг в MVP и отдельный реальный DSP-перенос после MVP; исходные IQ неизменяемы. Реализация ещё не начата.

ADR-024: утверждено хранение состояния записи рядом с IQ, глобальные настройки через QSettings; окончательный выбор файла или каталога открыт. Реализация ещё не начата.

ADR-025: утверждена политика обработки ошибок, безопасное восстановление, типизированные результаты и границы исключений; неизменяемость открытого IQ и ограничение mmap/SIGBUS. Реализация ещё не начата.

ADR-026: утверждены spdlog, шесть уровней, категории, асинхронная ограниченная очередь, ротация и фильтрация на лету. Реализация ещё не начата.

ADR-027: утверждены APT + CMake FetchContent, bootstrap.sh, CMake/Ninja presets, GoogleTest и общая сборка IDE/CI. Реализация ещё не начата.

ADR-028: утверждены независимый SDR-интерфейс, функциональный Mock SDR с Live/Recording, нативные аппаратные backend и опциональный SoapySDR во второй очереди (уточнение ADR-031), выделенные потоки приёма и записи, ограниченный пул буферов и контроль потерь. Формат записи утверждён в ADR-029; история и жизненный цикл активной записи ещё согласуются. Реализация не начата.

ADR-029: утверждены нативный формат записи SDR по умолчанию, опциональное преобразование (включая CF32), Raw IQ с автоматическими локальными метаданными, чтение собственных нативных записей и обязательное дальнейшее расширение SigMF. Реализация не начата.

ADR-030: утверждены ограниченная история эфира (RAM, позднее файловый ring buffer), независимые приём/просмотр/запись, Pause View/Go Live, сохранение выделения, pre-trigger и анализ опубликованных диапазонов растущего файла. Конкретные контракты и реализация ещё не начаты.

ADR-031: пользователь установил приоритет — сначала довести до ума offline Viewer, затем реализовать SDR/Mock/Live/Recording. Архитектуру и контракты обеих очередей согласовать до реализации Viewer. ADR-028–030 не отменены; конкретная реализация отложена во вторую очередь. Не допускать зависимости общих DSP/визуализации от конкретного источника. Следующий вопрос — точный общий контракт источника IQ и его совместимость с потоковым приёмом.

ADR-032: утверждены раздельные IIqStream и IIqDataSource, SourceSnapshot с динамическими границами и разрывами, 64-битные абсолютные индексы, различение EOF/будущих/истёкших данных, гарантии SampleBlock. Реализация не начата. Следующий вопрос — идентичность источника и сегменты при смене параметров и разрывах.


ADR-033: утверждена сегментная модель IQ при смене параметров и разрывах.
Пользователь уточнил место хранения метаданных; предложен массив сегментов в
существующем локальном JSON sidecar, без отдельных файлов для сегментов,
с логическим разделением recording/view. Точная схема, время и атомарное
обновление ещё согласуются. Реализация не начата.

ADR-034: пользователь утвердил единый версионированный JSON sidecar Raw IQ
с секциями recording (segments/gaps), view, markers и будущими annotations.
Уточнён выбор физической организации ADR-024; отдельные JSON сегментов не
нужны. Реализация не начата. Следующий вопрос — согласованность IQ и sidecar
при активной записи, атомарное обновление и восстановление.


ADR-035: утверждены единый владелец метаданных на сессию, атомарное сохранение
JSON, received/written/committed, checkpoints и восстановление незавершённой
записи. Viewer реализуется первым; потоковая согласованность — во второй
очереди. Точный протокол долговечности и быстрый выход при записи ещё
согласуются. Реализация не начата. Следующий вопрос — владение IQ-буферами,
ограничение удерживаемой памяти и backpressure.


ADR-036: утверждены неизменяемые опубликованные IQ-блоки, RAII lease,
ограниченный переиспользуемый pool, бюджеты и политики перегрузки.
Реализация не начата. Пользователь запросил DSP-конвертацию, экспорт времени
и полосы в новую запись, сырые результаты демодуляции без декодера, возможные
будущие склейку IQ и панорамы sweep. Требования зафиксированы, ADR-037 и
очерёдность конкретных функций ещё обсуждаются; Viewer сохраняет приоритет.


ADR-037: пользователь утвердил модульный DSP pipeline, независимые источники,
операции и sinks, неразрушающую обработку, общий writer для Recorder/ExportJob,
provenance и экспорт промежуточных результатов. Viewer остаётся первой очередью;
DSP/конвертация/экспорт — второй, редактор и sweep-панорамы позднее. Реализация
не начата. Следующий вопрос — типизированные контракты данных между DSP-модулями.

ADR-038: пользователь утвердил статическую типизацию DSP, совместимость
портов, ответвления экспорта и временную привязку; уточнил предпочтение
обычного текстового C++ программирования вместо визуального графа.
Не создавать универсальный DSP framework или редактор графов. Реализация
не начата. Следующий вопрос — контракт состояния DSP при границах блоков,
сегментов и разрывах.

ADR-039: утверждены stateless/stateful DSP, владение состоянием на сеанс,
непрерывность обработки на границах блоков, явная обработка разрывов,
переконфигурации и завершения, параллелизм только при математической
корректности. Обязательные тесты эквивалентности результата при разных
размерах транспортных блоков. Viewer первым, полноценный DSP во второй
очереди. Реализация не начата. Следующий вопрос — общая точная координатная
модель отсчётов, времени и привязки производных данных к источнику.

ADR-040: утверждена общая координатная модель с 64-битными индексами и
смещениями, сегментным временем, семантическими типами C++20, Qt-free
Coordinates и provenance преобразований. Viewer — первая очередь;
DSP/SDR/экспорт — вторая. Реализация не начата. Следующий вопрос — единая
сетка FFT/STFT, обработка границ сегментов и независимость тайлов.

ADR-041: утверждена детерминированная сетка FFT/STFT относительно начала
сегмента, независимость от тайлов/viewport/порядка расчёта, привязка времени
к центру окна, отсутствие неявного zero padding и пересечения разрывов.
Обязательные тесты эквивалентности точных спектральных кадров. Реализация
не начата. Следующий вопрос — точность измерений при использовании LOD.

ADR-042: утверждены независимый Qt-free Measurements, точный расчёт по IQ
или полным FFT-кадрам независимо от LOD, явные состояния результатов,
прогресс/отмена и перечень измерений первой очереди. Реализация не начата.
План завершения архитектурного обсуждения (предложение): вопросы 43–50 —
задачи/прогресс/отмена, события и GUI, состояние сессии, структура C++ API,
тестирование, производительность, критерии готовности Viewer, финальный
аудит и порядок реализации. Детали будущих DSP/SDR отложить до второй очереди.

ADR-043: утверждены менеджер длительных операций поверх ADR-019, панель
фоновых задач, жизненный цикл, прогресс, кооперативная отмена и типизированные
результаты с привязкой к сессии. Реализация не начата. Следующий заключительный
вопрос №44 — события между модулями и обновление GUI.

ADR-044: утверждены типизированные C++ вызовы/callbacks в core, Qt signals/slots
и queued connections в прикладном слое, bounded coalescing уведомлений,
начальные частоты 60 FPS / 10 Гц / 2 Гц, контроль lifetime и session/config IDs,
отказ от глобального Event Bus. Реализация не начата. Следующий заключительный
вопрос №45 — управление состоянием приложения и сессии.

ADR-045: утверждены разделение состояния приложения, RecordingSession и
ViewState, явное владение, безопасное переключение записей с сохранением
старой при ошибке, общие бюджеты и готовность к нескольким сессиям. Одна
активная запись в первой очереди. Реализация не начата. Следующий заключительный
вопрос №46 — структура исходников и границы публичных интерфейсов C++.

ADR-046: утверждены функциональная структура исходников, include/iqscope
для межмодульных контрактов, src/core для реализации, app/ui/render отдельно,
вложенные namespaces, модульный монолит и постепенное добавление будущих
подсистем. Реализация и перенос заготовок не начаты. Предыдущий push ADR-045
подтверждён GDI (e1a2ec8, PUBLISHED). Следующий вопрос №47 — стратегия тестирования.

ADR-047: утверждены GoogleTest + Qt Test + CTest, синтетические IQ с seed,
независимые аналитические/NumPy/SciPy эталоны, большие файлы вне Git,
регрессионные тесты и coverage без самоцели. Пользователь уточнил возможность
выполнять сборку и тесты через GDI на его локальной машине с SDK и библиотеками;
CI отдельно от push, общие скрипты. Предыдущий push ADR-046 подтверждён
(7bea766, PUBLISHED). Сборка, CI и реализация ещё не начаты. Следующий
заключительный вопрос №48 — профилирование и критерии производительности.

ADR-048: утверждены Performance Monitor, режимы Normal/Diagnostic/Profiling,
отдельные benchmarks и внешние профилировщики, цели отзывчивости Viewer и
замеры через GDI на машине пользователя. Численные пороги после baseline.
Предыдущий push ADR-047 подтверждён (2f502bc, PUBLISHED). Реализация,
сборка, CI и реальные замеры не начаты. Следующий заключительный вопрос
№49 — критерии готовности Viewer, затем №50 — финальный аудит и порядок
реализации.

ADR-049: пользователь утвердил критерии готовности первой очереди: полный
функциональный чек-лист Viewer, практический сценарий GQRX/LoRa, обязательные
проверки качества, реальные измерения и проверка контрактов второй очереди.
Предыдущий push ADR-048 подтверждён GDI (0ca92e3, PUBLISHED); checkout
восстановлен из опубликованного master. Реализация, сборка, CI и фактическая
приёмка ещё не начаты. Последний заключительный вопрос №50 — аудит архитектуры
и порядок начала реализации.


ADR-050: пользователь утвердил финальную ревизию и поэтапную реализацию.
Сверены ADR-001–049 и пять документов; актуализированы AGENTS, ROADMAP,
REQUIREMENTS, ARCHITECTURE и текущая сводка PROGRESS. Задачи FFTW/LOD/OpenGL,
настройки, логирование и обработка ошибок возвращены из раздела расширений
в этапы Viewer; измерения ADR-042 и JSON ADR-034 отражены в текущих требованиях.
Утверждение этапа 1 не отмечает реализацию. Открыты детализация API, точная
схема sidecar, численные допуски, baseline, доступность реальной GQRX-записи
и проверка SDK/CI; аппаратные детали и долговечность активной записи — вторая
очередь. Исходники и тесты не изменялись. Следующий этап — CMake/Ninja и CI.
