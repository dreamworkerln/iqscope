# 11.28. Self Benchmark и Build Provenance

- Design: Accepted
- Implementation: Partial
- Verification: Partial

**11.28. Integrated Self Benchmark & Build Provenance.**

Статус: утверждено пользователем 2026-12-12, включая наращивание benchmark
suites по мере реализации компонентов и упаковку каталога отчёта в архив.
Дополняет 11.18–11.26 и ADR-048/049. Встроенный Self Benchmark — постоянная
функция приложения, включая пользовательскую Release-сборку, для измерений
на реальном компьютере с фактическим Qt event loop, графическим backend,
драйверами и накопителем. Не заменяет Standard CI, Extended Stress,
Performance или Soak и не является самостоятельным доказательством приёмки.

**UI и orchestration.** Минимальный шаблон main menu с Help -> Benchmark...
(отдельное немодальное окно) и дальнейшим использованием BuildInfo в About
IQScope. Полная компоновка GUI/приборов остаётся отдельной задачей.
BenchmarkDialog: Quick / Standard / Extended benchmark profiles (не путать
со Standard CI), выбор доступных suites, Run, Cancel, progress, результаты
и сохранение отчёта; опция расширенных diagnostic metrics. Нереализованные
сценарии недоступны/Not supported, не фиктивный PASS. BenchmarkRunner
управляет сценариями отдельно от GUI; использовать реальные production
компоненты, общую реализацию сценариев для GUI/будущего CLI и Performance CI,
не дублировать алгоритмы. Qt-free вычислительные части сохраняют независимость
от Qt, GUI/GPU тесты выполняются с настоящим event loop и нужным контекстом.
Запуск, progress, запись отчёта и отмена не блокируют GUI; действуют Q7/8/10
(cooperative cancellation, lifetime, shutdown). Не создавать отдельный
неограниченный worker pool; тестовая сессия использует свои источники и
состояние кеша, не очищает пользовательский кеш и не меняет открытые записи
или ROI; тестовые ресурсы входят в общий ResourceBudget. Изолированные
сценарии и измерения под смешанной нагрузкой явно различаются; настройки
пользователя не изменять необратимо. Ограничивать время, RAM, GPU, временные
файлы и историю метрик; тесты реального I/O используют безопасный тестовый
каталог и реальные файлы, не перезаписывают пользовательские IQ.

**BuildInfo (compile-time provenance).** Расширить существующий Version,
сохраняя API version(): версия приложения, полный Git SHA, short SHA,
branch (detached/unknown при необходимости), dirty state, build configuration,
UTC build timestamp, compiler/version, C++ standard, Qt compile-time version,
FFTW version, sanitizer, target architecture и параметры сборки. Git metadata
определять при сборке, не требовать Git в runtime; CMake должен актуализировать
SHA/dirty при повторной сборке после смены HEAD/изменения исходников без
ручного configure. Недоступные данные — unknown, не guessed SHA; dirty
сборка не выдаётся за точное содержимое чистого commit. Не пересобирать весь
проект только ради metadata; точный CMake механизм определить при реализации.
Единый BuildInfo для About, logs, benchmarks и diagnostic reports. На момент
согласования Version содержит только IQSCOPE_VERSION, расширение ещё не
реализовано.

Первый инкремент BuildInfo реализован. [Карточка](../systems/BUILD_INFO.md)
и [локальные проверки](../../../todos/TODO_002_BUILD_INFO/evidence/LOCAL.md)
фиксируют текущее покрытие.

**SystemInfo (runtime).** CPU model/vendor, physical/logical cores, доступные
процессу CPU, ISA features, L1/L2/L3, governor/frequency/temperature при
доступности; RAM total/available, Swap; GPU model/vendor, VRAM при доступности,
GPU driver и фактические OpenGL vendor/renderer/version (различать software
rendering); display resolution/refresh/scaling; storage type/filesystem
тестового каталога; OS/distribution/kernel, Qt runtime version, Wayland/X11,
Qt platform plugin; system load before/during benchmark. Не выдавать
номинальную конфигурацию за фактическое окружение. Недоступные поля — N/A;
не собирать серийные номера, username/hostname или ненужные персональные
идентификаторы. Отделить сбор окружения от измеряемого участка benchmark.

**Расширяемые benchmark suites.** Стабильные идентификаторы/версии сценариев,
явные workload parameters, warm-up/repetitions, seed/dataset identity,
число наблюдений и duration; результаты только реально выполненных тестов.
Начальные suites — существующие FFT/STFT и ResourceBudget (reserve/release,
contention; FFT sizes, throughput). По мере добавления компонентов обязательно
расширять suites одновременно с их тестами/метриками: Cache/LRU (lookup,
acquire/publication/eviction), Scheduler (submit/queue/throughput), dedup
(1–32 consumers), Prefetch/LOD (usefulness, Exact/Sparse, latency), IQ File I/O
(sequential/random, отдельно application cache и OS page cache), GPU upload,
Renderer frame time/FPS/dropped frames, GUI/event-loop/end-to-end latency,
ROI Time Crop throughput и дальнейшие поддерживаемые компоненты. Не требовать
реализации всех suites до появления инфраструктуры. Не менять существующие
11.18 targets, 11.25 correctness gates или утверждённые diagnostics modes.

**Отчётность и переносимость.** Каждый запуск автоматически сохраняется в
отдельном уникальном каталоге benchmarks (UTC timestamp + short SHA + run ID;
путь доступен пользователю). Основной versioned `report.json`: run ID,
start/end UTC, статус Completed/Cancelled/Failed/Incomplete, profile/suites,
BuildInfo, SystemInfo, фактические настройки Scheduler/ResourceBudget/FFT,
workload/dataset/seed, timing distribution и throughput, агрегированные
метрики всех участвующих подсистем, ошибки/причины skip, warnings и ссылки
на дополнительные файлы. `report.html` — автономное человекочитаемое
представление того же JSON с таблицами/графиками; опциональный `metrics.csv`
— ограниченная временная история с timestamp/units/sample interval,
`benchmark.log` — события и ошибки. JSON остаётся самодостаточным для
основного анализа; CSV не обязателен. Сохранять частичные отчёты при отмене
или ошибке, не маркировать неполный прогон как успешный. Разделять outcome
benchmark и outcome сохранения/архивации. После завершения записи файлов
автоматически создать ZIP всего каталога отчёта рядом с ним для удобной
передачи одним файлом (без исходных IQ/тестовых больших файлов); не удалять
каталог, не отправлять архив автоматически. Публиковать ZIP только после
успешной записи; ошибка упаковки не уничтожает готовый отчёт. Пользователю
показать путь к каталогу и архиву. Точный способ ZIP и schema/API уточнить
при реализации без новых необязательных runtime-зависимостей.

**Baseline.** Позднее сравнение с ранее сохранённым отчётом: baseline/current,
абсолютное и относительное изменение latency/throughput/памяти, направление
улучшения зависит от метрики. Проверять совместимость hardware, build type,
suite version, нагрузки, diagnostic mode и настроек; dirty/Debug/sanitizer
или несопоставимые прогоны явно отмечать. Не смешивать демонстрационные
числа, реальные измерения и CI gates. Правило >10% воспроизводимой деградации
из 11.23 сохраняется. Performance CI и Self Benchmark могут использовать те
же сценарии, но отчёт явно различает окружения и режимы выполнения.

**Приоритет реализации.** После базового ResourceBudget (11.26.1) и проверки
его Standard CI, до продолжения 11.26.2, создать инфраструктуру: (1) BuildInfo,
(2) SystemInfo, (3) минимальное main menu, (4) Help -> Benchmark и dialog,
(5) BenchmarkRunner/report writer/ZIP, (6) FFT/STFT и ResourceBudget suites.
Далее сохранить порядок 11.26.2–10 и расширять suites вместе с компонентами;
сравнение baseline — по мере появления сопоставимых измерений. Это явное
дополнение к 11.26, не перенос полной GUI-разработки вперёд и не изменение
CI wiring/анализаторов. Проверить актуальность встроенного SHA при rebuild,
unknown/dirty metadata, отчётность, отмену, архив и ошибки записи, GUI
responsiveness и реальные измерения в Release-сборке; отсутствующий SDK
или hardware отмечать как ограничение. На текущем шаге утверждён контракт,
не реализация и не результат benchmark.

**Согласованное исключение.** Владелец подтвердил, что готовое Help → About
IQScope с данными BuildInfo добавлено отдельным изменением до SystemInfo.
Исключение касается только меню, необходимого для About, и самого диалога.
Следующий инкремент по 11.28 — SystemInfo.
[Границы изменения и проверка About](../../../todos/TODO_003_BASE_GUI/TODO.md#progress).

