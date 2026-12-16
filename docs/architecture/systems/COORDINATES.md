# Координаты сигнала и физический ROI

- Design: Accepted
- Implementation: Implemented
- Verification: Partial
- Scope: базовые координаты отсчётов, времени и частоты, валидация физического ROI относительно сегментов.

## Назначение и границы

Qt-free core предоставляет типы и преобразования координат сигнала.
`PhysicalRoi` описывает выделение в физических координатах, а проверка
сопоставляет его с сегментами источника. Преобразования viewport и полный
сценарий работы с ROI описаны в отдельных контрактах.

## Переиспользование и проверки

- [ADR-040](../../adr/ADR-040-coordinates.md), [контракты ROI](../contracts/ROI_CONTRACTS.md).
- [API координат](../../../include/iqscope/coordinates), [реализация](../../../src/core/coordinates).
- [Unit-тесты координат и ROI](../../../tests/unit/coordinates).
