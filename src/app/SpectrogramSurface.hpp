#pragma once
#include <QAbstractNativeEventFilter>
#include <QElapsedTimer>
#include <cstdint>
#include <QMatrix4x4>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QPointF>
#include <QSet>
#include <QTimer>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QHBoxLayout;
class QVBoxLayout;
namespace iqscope::app {
struct SpectrogramLevels {
    int low;
    int high;
    bool operator==(const SpectrogramLevels&) const = default;
};

class SpectrogramSurface final : public QOpenGLWidget, protected QOpenGLExtraFunctions {
  public:
    explicit SpectrogramSurface(QWidget* canvas);
    ~SpectrogramSurface() override;
    void tools(QHBoxLayout* layout, QVBoxLayout* cameras);
    void beginGrid(int columns, int rows);
    void accumulate(int x, int y, float power);
    void publish();
    void describe(double first, double last, std::function<QString(double)> frequency,
                  const QList<QRgb>& colors, SpectrogramLevels levels, double floor, bool sparse,
                  std::optional<std::pair<double, double>> selection);
    QPointF dataPoint(QPointF pixel) const;
#ifdef IQSCOPE_PROFILING
    [[nodiscard]] bool usesNativeWheel() const { return wheelFilter_ != nullptr; }
#endif
    bool wheel(QWheelEvent* event);
    bool key(QKeyEvent* event);
    void stopMotion();
    bool mouse(QMouseEvent* event);
    void resetCamera();

  protected:
    bool eventFilter(QObject* receiver, QEvent* event) override;
    void initializeGL() override;
    void paintGL() override;

  private:
    class WheelFilter;
    std::unique_ptr<WheelFilter> wheelFilter_;
    void zoomAt(QPointF position, double steps);
    void release();
    QMatrix4x4 projection() const;
    QPointF screen(double x, double y, double z) const;
    void labels(QPainter& p);
    void pick();
    QVector3D unproject(QPointF pixel, float depth) const;
    void moveCamera(QPointF pixels);
    void advanceCamera();
#ifdef IQSCOPE_PROFILING
    std::uint64_t gridSerial_{};
    std::uint64_t paintSerial_{};
    std::uint64_t paintedInput_{};
    std::uint64_t paintedGrid_{};
    qint64 gridStartUs_{};
    qint64 paintStartUs_{};
#endif
    QTimer motion_;
    QElapsedTimer clock_;
    QSet<int> keys_;
    // World coordinates at the centre of the view, after panning or zooming.
    QVector3D pickedPosition_;
    QVector3D target_{.5F, .5F, .5F};
    bool perspective_{};
    bool pointOrbit_{};
    struct OrbitDelta {
        float yaw;
        float tilt;
    };
    void orbit(OrbitDelta delta);
    std::optional<QVector3D> orbitPoint_;
    float zoom_{1};
    bool panning_{};
    std::unique_ptr<QOpenGLShaderProgram> shader_;
    GLuint vao_{}, texture_{}, palette_{};
    std::vector<float> power_;
    int cols_{}, rows_{};
    float peak_{}, top_{1};
    float yaw_{-15}, tilt_{50}, relief_{1};
    bool linear_{}, dirty_{true}, paletteDirty_{true}, sparse_{};
    double first_{}, last_{}, floor_{-160};
    int low_{-100}, high_{0};
    QList<QRgb> colors_;
    std::function<QString(double)> frequency_;
    std::optional<std::pair<double, double>> selection_;
    std::optional<QPointF> drag_;
    QPointF cursor_{-1, -1};
    std::optional<QPointF> hit_;
    QString hint_;
};
} // namespace iqscope::app
