## **1. Последовательность дальнейших работ IQScope**

Краткий план для продолжения работы, в том числе в новом чате:

**Текущий приоритет:** доработать универсальный шаблон
[agent-driven-development](../../agent-driven-development/README.md), согласовать
детали [D11–D27](../../agent-driven-development/TASK_MANAGEMENT_DESIGN.md),
реализовать и проверить TODO-инструментарий. Все согласования сохранять
[внутри шаблона](../../agent-driven-development/AGENTS.md). Затем вернуться к
следующему списку; остальные работы пока приостановлены.

1. Согласовать новую структуру архитектурной документации.

2. Выполнить реорганизацию документации без потери согласованных решений.

3. Проверить полноту переноса, commit + GDI push.

4. Разобрать CI FAIL для ResourceBudget, исправить причины, повторить CI.

5. Реализовать BuildInfo с Git SHA и характеристиками сборки.

6. Реализовать SystemInfo.

7. Добавить MainMenu и Help → Benchmark.

8. Реализовать BenchmarkRunner, отчётность и ZIP-архивирование.

9. Добавить benchmark suites для ResourceBudget и FFT/STFT.

10. Реализовать Typed Cache, LRU, CacheLease.

11. Реализовать STFT keys, tile geometry и revision handling.

12. Реализовать FftContextPool.

13. Реализовать TaskScheduler.

14. Реализовать InFlightRegistry, подписки и cancellation.

15. Реализовать Prefetch и LOD.

16. Завершить интеграцию, диагностику и Shutdown.

17. Провести полную приёмку Cache / Scheduler: Standard CI, Extended Stress, Performance, Soak.

18. Зафиксировать Performance Baseline.

19. Продолжить разработку инструментов, Renderer, ROI и остальных подсистем согласно ROADMAP.

Тесты, диагностику и benchmark suites добавляем одновременно с реализацией соответствующих компонентов. Commit + GDI push — после каждого значимого этапа.
