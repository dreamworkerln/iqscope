# Координаты сигнала и физический ROI

## L2 coordinates

- Design: Accepted
- Implementation: Implemented
- Verification: Partial
- Scope: Базовые координаты отсчётов, времени и частоты, валидация физического ROI относительно сегментов.

### Purpose and capabilities

Преобразования координат и представление диапазона в физических единицах.

### Owner and boundaries

Qt-free core. Экранный viewport и полный ROI workflow за пределами данного инкремента.

### Interfaces

Публичные типы координат и PhysicalRoi.

### Reuse / extension points

Использовать существующие преобразования для диапазонов; контракт viewport определён отдельно.

### Сохранённое описание и навигация

### Назначение и границы

Qt-free core предоставляет типы и преобразования координат сигнала.
`PhysicalRoi` описывает выделение в физических координатах, а проверка
сопоставляет его с сегментами источника. Преобразования viewport и полный
сценарий работы с ROI описаны в отдельных контрактах.

### Переиспользование и проверки

- [ADR-040](../../adr/ADR-040-coordinates.md), [контракты ROI](../contracts/ROI_CONTRACTS.md).
- [API координат](../../../include/iqscope/coordinates), [реализация](../../../src/core/coordinates).
- [Unit-тесты координат и ROI](../../../tests/unit/coordinates).

### Architecture references

| Role | Reference |
| --- | --- |
| Specification | [Координатная модель](#l3-coordinates) |
| Source | [PhysicalRoi.cpp](../../../src/core/coordinates/PhysicalRoi.cpp) |
| Tests | [PhysicalRoiTest.cpp](../../../tests/unit/coordinates/PhysicalRoiTest.cpp) |
| Evidence | [Исторические результаты с ограничениями](../../history/PROGRESS.md) |
| ADR | [Координаты](../../adr/ADR-040-coordinates.md) |

## L3 coordinates

Каноническая [координатная модель и физический ROI](../../adr/ADR-040-coordinates.md). Смежные правила хранения и обработки — в [ROI-1–4](../contracts/ROI_CONTRACTS.md).
