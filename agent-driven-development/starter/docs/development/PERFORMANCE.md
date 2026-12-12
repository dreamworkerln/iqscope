# Performance and diagnostics

Если применимо: измерять реальные production components, фиксировать версию
сборки, параметры среды/нагрузки, warmup/repetitions, размер выборки, latency
percentiles, throughput, ресурсы и состояние diagnostics. Различать строгие
контракты correctness/resource bounds и эмпирические performance targets.

Хранить machine-readable results и human-readable summary, baseline и условия
сопоставимости. Отдельно отмечать incomplete/cancelled/failed; неизвестное не
равно нулю. Не сравнивать несовместимые режимы/версии нагрузки без пояснения.
Конкретные метрики, пороги и способы хранения определяет проект.
