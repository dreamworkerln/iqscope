# Измерения IQScope

Стратегия измерений и профилирования задана [ADR-048](../adr/ADR-048-performance.md).
Критерии ресурсов и штатного завершения находятся в
[Cache/Scheduler](../architecture/contracts/CACHE_SCHEDULER.md), а сценарии
работы с ROI и контроль приёмки — в [ROI workflow](../architecture/contracts/ROI_WORKFLOW.md).
[Контракт 11.28](../architecture/contracts/SELF_BENCHMARK.md) определяет
Self Benchmark и происхождение сборки. Его планируемые проверки оцениваются
отдельно от результатов Standard CI.
