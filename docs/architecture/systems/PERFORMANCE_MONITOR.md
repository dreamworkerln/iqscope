# Performance Monitor

## L2 performance-monitor

- Design: Accepted
- Implementation: Partial
- Verification: Partial
- Scope: Вкладочная панель текущих метрик процесса и фоновых задач STFT.

### Purpose and capabilities

Показывает текущую диагностику приложения по группам метрик.

### Owner and boundaries

Qt application владеет виджетом, его видимостью и периодическим обновлением.
Подсистемы владеют собственными счётчиками и снимками.

### Interfaces

View → Performance Monitor переключает видимость. Отстыкованная панель
предоставляет переключатель Always on top.

### Reuse / extension points

Для памяти процесса используется существующий ProcessMemoryStats. Группы
и будущие источники перечислены в [TODO_003](../../../todos/TODO_003_BASE_GUI/TODO.md#согласованные-метрики).

### Implementation scope

Панель, переключение вкладок, отстыковка, закрепление и показ памяти
процесса работают через точку входа приложения. Scheduler и Prefetch / LOD
показывают выборки реальных STFT-задач Quick Benchmark, включая последний
снимок после прогона. Вкладки предлагают выбор источника между живым прототипом Spectrogram и
Quick Benchmark. Для Spectrogram задержка первого тайла отсчитывается от
изменения вида до подготовки изображения. Для Quick она измеряется от
заявки до готового тайла. Вкладки остальных групп
показывают недоступность до подключения источников.

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Поведение панели](#поведение-панели) |
| Source | [PerformanceMonitorDock.cpp](../../../src/app/PerformanceMonitorDock.cpp) |
| Tests | [Viewer.Startup](../../../CMakeLists.txt) |
| Evidence | [Release smoke](../../../todos/TODO_003_BASE_GUI/TODO.md#проверка-базовой-панели) |
| ADR | [ADR-048](../../adr/ADR-048-performance.md) |
| ADR | [ADR-044](../../adr/ADR-044-notifications.md) |

## Поведение панели

Главное окно при запуске развёрнуто. Performance Monitor скрыт и открывается
справа через меню View. Вкладки над показаниями переключают группы метрик.
Панель можно отстыковать, вернуть в док и скрыть. Для отдельного окна доступен
переключатель Always on top.

Первая группа отображает текущий и пиковый RSS. Anonymous/file RSS, PSS,
swap и virtual size доступны в раскрываемых деталях. Снимки читаются вне GUI, пока панель видна, с пределом
2 Гц по ADR-044 и одним незавершённым замером. Отсутствующие показания
обозначаются явно. Managed RAM будет показана отдельно при наличии рабочего
источника ResourceBudget приложения.
