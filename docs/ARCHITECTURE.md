# Архитектурные решения IQScope

ADR-001–053 утверждены. Более поздние ADR уточняют ранние; открытые
сигнатуры, численные допуски и форматы детализируются перед реализацией
соответствующих модулей в рамках ADR-050. Утверждение не означает реализацию.
Редакция 2026-12-10: ADR-051–053 — утверждённые расширения после MVP;
в первой очереди обязательна совместимость контрактов, а не их реализация
(ADR-031/049/050).

Начните с [карты механизмов](architecture/SYSTEM_MAP.md) и
[индекса решений](adr/README.md). Границы ядра и зависимости — ADR-001–003,
порядок реализации — ADR-031/046/049/050. Ниже сохранены входные заголовки
исходного документа для ссылок на отдельные решения.

## ADR-001. Независимость вычислительного ядра от Qt

[Читать раздел](adr/ADR-001-qt-free-core.md)

## ADR-002. Модульный монолит

[Читать раздел](adr/ADR-002-modular-monolith.md)

## ADR-003. Ациклические зависимости модулей

[Читать раздел](adr/ADR-003-dependencies.md)

## ADR-004. Одна активная запись в MVP

[Читать раздел](adr/ADR-004-active-recording.md)

## ADR-005. Владение ресурсами и быстрое завершение приложения

[Читать раздел](adr/ADR-005-ownership-shutdown.md)

## ADR-006. Полный read-only mmap

[Читать раздел](adr/ADR-006-read-only-mmap.md)

## ADR-007. Диапазонный доступ через SampleBlock

[Читать раздел](adr/ADR-007-sample-block.md)

## ADR-008. Формат IQ и метаданные

[Читать раздел](adr/ADR-008-iq-format.md)

### Требования к навигации (уточнение пользователя)

[Читать раздел](adr/ADR-008-iq-format.md#требования-к-навигации-уточнение-пользователя)

## ADR-009. Навигация, управление и ориентации спектрограммы

[Читать раздел](adr/ADR-009-navigation.md)

## ADR-010. Компоновка представлений и измерительные инструменты

[Читать раздел](adr/ADR-010-views-measurements.md)

## ADR-011. Ленивое вычисление спектрограммы и двусторонний prefetch

[Читать раздел](adr/ADR-011-lazy-spectrogram.md)

## ADR-012. Полночастотные временные тайлы

[Читать раздел](adr/ADR-012-frequency-tiles.md)

## ADR-013. Размер тайлов и бюджеты памяти

[Читать раздел](adr/ADR-013-tile-budget.md)

## ADR-014. Политика вытеснения и сменные backend спектрального кэша

[Читать раздел](adr/ADR-014-cache-eviction.md)

## ADR-015. Ключи спектрального кэша и инвалидация

[Читать раздел](adr/ADR-015-cache-invalidation.md)

## ADR-016. Независимость демодуляции от визуализации

[Читать раздел](adr/ADR-016-demodulation.md)

## ADR-017. Прогрессивный LOD спектрограммы

[Читать раздел](adr/ADR-017-spectrogram-lod.md)

## ADR-018. Min/Max LOD огибающей и осциллограммы

[Читать раздел](adr/ADR-018-waveform-lod.md)

## ADR-019. Единый планировщик вычислительных задач

[Читать раздел](adr/ADR-019-scheduler.md)

## ADR-020. FFTW-контексты и управление ресурсами

[Читать раздел](adr/ADR-020-fftw-contexts.md)

## ADR-021. GPU-отрисовка спектрограммы

[Читать раздел](adr/ADR-021-gpu-renderer.md)

## ADR-022. Нормализация спектральной мощности

[Читать раздел](adr/ADR-022-power-normalization.md)

## ADR-023. Виртуальный частотный сдвиг и DSP-перенос

[Читать раздел](adr/ADR-023-frequency-shift.md)

## ADR-024. Сохранение настроек и состояния записи

[Читать раздел](adr/ADR-024-app-settings.md)

## ADR-025. Обработка ошибок и повреждённых данных

[Читать раздел](adr/ADR-025-data-errors.md)

## ADR-026. Логирование

[Читать раздел](adr/ADR-026-logging.md)

## ADR-027. Сборка и управление зависимостями

[Читать раздел](adr/ADR-027-build.md)

## ADR-028. SDR-приём и запись IQ: независимые backend

[Читать раздел](adr/ADR-028-sdr-backends.md)

## ADR-029. Форматы записи IQ и метаданные SDR

[Читать раздел](adr/ADR-029-recording-formats.md)

## ADR-030. История эфира и непрерывная запись

[Читать раздел](adr/ADR-030-air-history.md)

## ADR-031. Две очереди реализации, единая архитектура

[Читать раздел](adr/ADR-031-delivery-stages.md)

## ADR-032. Раздельные потоковый и диапазонный контракты IQ

[Читать раздел](adr/ADR-032-iq-source.md)

## ADR-033. Сегментная модель IQ и метаданные сегментов

[Читать раздел](adr/ADR-033-segments.md)

## ADR-034. Единый версионированный JSON sidecar для Raw IQ

[Читать раздел](adr/ADR-034-sidecar.md)

## ADR-035. Согласованность IQ и метаданных, атомарное сохранение

[Читать раздел](adr/ADR-035-recording-recovery.md)

## ADR-036. Владение IQ-буферами и управление перегрузкой

[Читать раздел](adr/ADR-036-iq-buffers.md)

## ADR-037. Модульный DSP Pipeline и неразрушающий экспорт

[Читать раздел](adr/ADR-037-dsp-export.md)

## ADR-038. Типизированные DSP-компоненты и программная композиция

[Читать раздел](adr/ADR-038-typed-dsp.md)

## ADR-039. Состояние DSP-компонентов и независимость от границ блоков

[Читать раздел](adr/ADR-039-dsp-state.md)

## ADR-040. Единая координатная модель сигнала

[Читать раздел](adr/ADR-040-coordinates.md)

## ADR-041. Детерминированная сетка FFT/STFT и границы тайлов

[Читать раздел](adr/ADR-041-stft-grid.md)

## ADR-042 — независимые измерения и точность независимо от LOD

[Читать раздел](adr/ADR-042-measurement-lod.md)

## ADR-043 — длительные операции, прогресс и отмена

[Читать раздел](adr/ADR-043-long-operations.md)

## ADR-044 — уведомления между модулями и обновление GUI

[Читать раздел](adr/ADR-044-notifications.md)

## ADR-045 — владение состоянием приложения и сессии

[Читать раздел](adr/ADR-045-session-state.md)

## ADR-046 — структура исходников и межмодульные интерфейсы C++

[Читать раздел](adr/ADR-046-source-layout.md)

## ADR-047 — стратегия тестирования

[Читать раздел](adr/ADR-047-testing.md)

## ADR-048 — профилирование и критерии производительности

[Читать раздел](adr/ADR-048-performance.md)

## ADR-049 — критерии готовности первой очереди (Definition of Done)

[Читать раздел](adr/ADR-049-viewer-dod.md)

## ADR-050. Финальная ревизия и переход к поэтапной реализации

[Читать раздел](adr/ADR-050-implementation-workflow.md)

### Независимость приборов от компоновки GUI (уточнение 2026-12-10)

[Читать раздел](adr/ADR-050-implementation-workflow.md#независимость-приборов-от-компоновки-gui-уточнение-2026-12-10)

### Контракты расширений ADR-051–053 (согласующая редакция 2026-12-10)

[Читать раздел](adr/ADR-050-implementation-workflow.md#контракты-расширений-adr-051053-согласующая-редакция-2026-12-10)

## ADR-051. Фазовый анализ комплексных IQ-сигналов

[Читать раздел](adr/ADR-051-phase.md)

### Математические соглашения

[Читать раздел](adr/ADR-051-phase.md#математические-соглашения)

### Данные, LOD и ресурсы

[Читать раздел](adr/ADR-051-phase.md#данные-lod-и-ресурсы)

### Приёмка и границы

[Читать раздел](adr/ADR-051-phase.md#приёмка-и-границы)

## ADR-052. Осциллограф с цифровым выделением частотного канала

[Читать раздел](adr/ADR-052-channel-waveform.md)

### Решение и границы расширения после MVP

[Читать раздел](adr/ADR-052-channel-waveform.md#решение-и-границы-расширения-после-mvp)

### Математика и параметры

[Читать раздел](adr/ADR-052-channel-waveform.md#математика-и-параметры)

### Интеграция и ресурсы

[Читать раздел](adr/ADR-052-channel-waveform.md#интеграция-и-ресурсы)

### Приёмка

[Читать раздел](adr/ADR-052-channel-waveform.md#приёмка)

## ADR-053. Спектральный анализ выделенного временного интервала

[Читать раздел](adr/ADR-053-selection-spectrum.md)

### Интерфейс и семантика выделения

[Читать раздел](adr/ADR-053-selection-spectrum.md#интерфейс-и-семантика-выделения)

### Методы вычисления

[Читать раздел](adr/ADR-053-selection-spectrum.md#методы-вычисления)

### Архитектура и ресурсы

[Читать раздел](adr/ADR-053-selection-spectrum.md#архитектура-и-ресурсы)

### Приёмка и границы

[Читать раздел](adr/ADR-053-selection-spectrum.md#приёмка-и-границы)

## Уточнение Cache/Scheduler: согласованные вопросы 1–11

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md)

### 1. Границы ответственности (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#1-границы-ответственности-вариант-c)

### 2. Идентичность и инвалидация (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#2-идентичность-и-инвалидация-вариант-c)

### 3. Геометрия CPU-тайлов (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#3-геометрия-cpu-тайлов-вариант-c)

### 4. Общий бюджет управляемой памяти (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#4-общий-бюджет-управляемой-памяти-вариант-c)

### 5. LRU, pinning и lifetime (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#5-lru-pinning-и-lifetime-вариант-c)

### Дополнение к вопросам 4–5: как измеряется память

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#дополнение-к-вопросам-45-как-измеряется-память)

### Утверждённые диагностические метрики (дополнение ADR-048)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#утверждённые-диагностические-метрики-дополнение-adr-048)

### 6. Worker pool и FFT-контексты (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#6-worker-pool-и-fft-контексты-вариант-c)

#### Worker Statistics (утверждён пункт 6.8)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#worker-statistics-утверждён-пункт-68)

### 7. Приоритеты, bounded queues и starvation (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#7-приоритеты-bounded-queues-и-starvation-вариант-c)

#### Scheduler Statistics (утверждён пункт 7.9)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#scheduler-statistics-утверждён-пункт-79)

### 8. Дедупликация, независимые подписки, отмена и stale results (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#8-дедупликация-независимые-подписки-отмена-и-stale-results-вариант-c)

#### Request & Deduplication Statistics (утверждён пункт 8.12)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#request-deduplication-statistics-утверждён-пункт-812)

### 9. Prefetch и прогрессивный LOD (вариант C)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#9-prefetch-и-прогрессивный-lod-вариант-c)

#### Prefetch & LOD Statistics (утверждён пункт 9.13)

[Читать раздел](architecture/contracts/CACHE_SCHEDULER.md#prefetch-lod-statistics-утверждён-пункт-913)

## Уточнение ADR-010/034–035/037/049–050: поиск и исследование ROI

[Читать раздел](architecture/contracts/ROI_WORKFLOW.md)

### 10. Shutdown и lifecycle (вариант C)

[Читать раздел](architecture/contracts/ROI_WORKFLOW.md#10-shutdown-и-lifecycle-вариант-c)

#### 10.14. Shutdown & Lifecycle Statistics

[Читать раздел](architecture/contracts/ROI_WORKFLOW.md#1014-shutdown-lifecycle-statistics)

#### 10.15. Критерии успешного штатного завершения

[Читать раздел](architecture/contracts/ROI_WORKFLOW.md#1015-критерии-успешного-штатного-завершения)

### Дополнительная диагностика вопросов 1–5 (утверждено)

[Читать раздел](architecture/contracts/ROI_WORKFLOW.md#дополнительная-диагностика-вопросов-15-утверждено)

### Вопрос 11. Тестирование, профилирование и приёмка (C)

[Читать раздел](architecture/contracts/ROI_WORKFLOW.md#вопрос-11-тестирование-профилирование-и-приёмка-c)

## Уточнение ROI-1–4 (2026-12-12): хранение, view, материализация и DSP

[Читать раздел](architecture/contracts/ROI_CONTRACTS.md)

### ROI-1. Коллекция и проверка оригинала

[Читать раздел](architecture/contracts/ROI_CONTRACTS.md#roi-1-коллекция-и-проверка-оригинала)

### ROI-2. IqSourceView

[Читать раздел](architecture/contracts/ROI_CONTRACTS.md#roi-2-iqsourceview)

### ROI-3. Материализация и provenance (MVP)

[Читать раздел](architecture/contracts/ROI_CONTRACTS.md#roi-3-материализация-и-provenance-mvp)

### ROI-4. DSP-преобразования (вторая очередь)

[Читать раздел](architecture/contracts/ROI_CONTRACTS.md#roi-4-dsp-преобразования-вторая-очередь)

### Состояние согласования

[Читать раздел](architecture/contracts/ROI_CONTRACTS.md#состояние-согласования)
