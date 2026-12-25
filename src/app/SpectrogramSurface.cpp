#include "SpectrogramSurface.hpp"
#ifdef IQSCOPE_PROFILING
#include "ViewerWheelTrace.hpp"
#endif
#include "ViewerX11Wheel.hpp"
#ifdef IQSCOPE_PROFILING
#include <QScopeGuard>
#endif
#include "ViewerHotkeys.hpp"
#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QTabBar>
#include <QVBoxLayout>
#include <QVector4D>
#include <algorithm>
#include <cmath>

namespace iqscope::app {
class SpectrogramSurface::WheelFilter final : public QAbstractNativeEventFilter {
  public:
    WheelFilter(SpectrogramSurface& surface, int opcode) : surface_(surface), opcode_(opcode) {
        qApp->installNativeEventFilter(this);
    }
    ~WheelFilter() override { qApp->removeNativeEventFilter(this); }

    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override {
#if defined(IQSCOPE_HAVE_XCB) && QT_CONFIG(xcb)
        if (type != "xcb_generic_event_t" || !message)
            return false;
        if ((static_cast<const xcb_generic_event_t*>(message)->response_type & 0x7f) != XCB_GE_GENERIC)
            return false;
        const auto step = x11wheel::decode(*static_cast<const xcb_ge_generic_event_t*>(message), opcode_);
        if (!step)
            return false;
#ifdef IQSCOPE_PROFILING
        const auto reject = [&](const char* reason) {
            if (wheeltrace::enabled)
                traceRejection(*step, reason);
            return false;
        };
#else
        constexpr auto reject = [](const char*) { return false; };
#endif
        if (step->device == step->source || !step->source)
            return reject("source");
        if (step->modifiers)
            return reject("modifier");
        if (!surface_.isVisible())
            return reject("hidden");
        if (QApplication::activeModalWidget() || QApplication::activePopupWidget())
            return reject("modal_or_popup");
        const auto* host = QWidget::find(step->window);
        if (!host)
            return reject("unknown_window");
        if (host->window() != surface_.window())
            return reject("other_window");
        const auto position = step->position / host->devicePixelRatioF();
        const auto* hit = host->childAt(position.toPoint());
        if (host != surface_.parentWidget() && hit != surface_.parentWidget())
            return reject("child");
        const auto local = surface_.mapFrom(host, position);
        if (!surface_.rect().contains(local.toPoint()))
            return reject("outside");
#ifdef IQSCOPE_PROFILING
        if (wheeltrace::enabled) {
            ++wheeltrace::inputId;
            wheeltrace::log("WTRACE step t_us=%lld id=%llu x_ms=%u device=%d source=%d dir=%d x=%.1f y=%.1f",
                            wheeltrace::nowUs(), static_cast<qulonglong>(wheeltrace::inputId), step->timestamp,
                            step->device, step->source, step->direction, local.x(), local.y());
        }
#endif
        surface_.zoomAt(local, step->direction);
#else
        Q_UNUSED(type);
        Q_UNUSED(message);
#endif
        // Qt still needs the motion stream to track smooth-scroll axes.
        return false;
    }

  private:
#if defined(IQSCOPE_PROFILING) && defined(IQSCOPE_HAVE_XCB) && QT_CONFIG(xcb)
    static void traceRejection(const x11wheel::Step& step, const char* why) {
        const auto* host = QWidget::find(step.window);
        const auto position = step.position / (host ? host->devicePixelRatioF() : 1.);
        const auto* hit = host ? host->childAt(position.toPoint()) : nullptr;
        const auto widget = [](const QWidget* w) { return w ? w->metaObject()->className() : "-"; };
        wheeltrace::log("WTRACE reject t_us=%lld x_ms=%u device=%u source=%u dir=%d reason=%s "
                        "window=%u host=%s hit=%s object=%s popup=%s modal=%s x=%.1f y=%.1f mods=%x",
                        wheeltrace::nowUs(), step.timestamp, step.device, step.source, step.direction,
                        why, step.window, widget(host), widget(hit), hit ? qPrintable(hit->objectName()) : "-",
                        widget(QApplication::activePopupWidget()), widget(QApplication::activeModalWidget()),
                        position.x(), position.y(), step.modifiers);
    }
#endif
    SpectrogramSurface& surface_;
    int opcode_;
};

SpectrogramSurface::SpectrogramSurface(QWidget* canvas) : QOpenGLWidget(canvas) {
    setObjectName(QStringLiteral("spectrogramSurface"));
#if defined(IQSCOPE_HAVE_XCB) && QT_CONFIG(xcb)
    if (x11wheel::mode == "C") {
        const int opcode = x11wheel::opcode(*qApp);
        if (opcode)
            wheelFilter_ = std::make_unique<WheelFilter>(*this, opcode);
    }
#endif
#ifdef IQSCOPE_PROFILING
    wheeltrace::log("WTRACE x11_mode t_us=%lld active=%d", wheeltrace::nowUs(), bool(wheelFilter_));
    if (x11wheel::mode == "C" && !wheelFilter_)
        qWarning("Wheel mode C unavailable: using Qt instead of XInput2");
#endif
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setDepthBufferSize(24);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    setFormat(fmt);
#ifdef IQSCOPE_PROFILING
    if (wheeltrace::enabled) {
        connect(this, &QOpenGLWidget::frameSwapped, this, [this] {
            const auto now = wheeltrace::nowUs();
            if (paintSerial_)
                wheeltrace::log("WTRACE swap t_us=%lld frame=%llu grid=%llu id=%llu paint_to_swap_us=%lld",
                      now, static_cast<qulonglong>(paintSerial_), static_cast<qulonglong>(paintedGrid_),
                      static_cast<qulonglong>(paintedInput_), now - paintStartUs_);
        });
    }
#endif
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget* previous, QWidget* current) {
        if (previous)
            previous->removeEventFilter(this);
        if (!keys_.isEmpty())
            stopMotion();
        if (!current || current->window() != window())
            return;
        // Tab bars and non-editing controls may keep focus after a click.
        // Never intercept typing in an editor or an open popup.
        const auto* combo = qobject_cast<QComboBox*>(current);
        if (qobject_cast<QTabBar*>(current) || qobject_cast<QAbstractButton*>(current) ||
            qobject_cast<QScrollBar*>(current) || (combo && !combo->isEditable()))
            current->installEventFilter(this);
    });
    motion_.setInterval(16);
    motion_.setTimerType(Qt::PreciseTimer);
    connect(&motion_, &QTimer::timeout, this, &SpectrogramSurface::advanceCamera);
}
SpectrogramSurface::~SpectrogramSurface() {
    if (context())
        disconnect(context(), &QOpenGLContext::aboutToBeDestroyed, this, &SpectrogramSurface::release);
    release();
}
void SpectrogramSurface::release() {
    if (!context() || !vao_)
        return;
    makeCurrent();
    glDeleteTextures(1, &texture_);
    glDeleteTextures(1, &palette_);
    glDeleteVertexArrays(1, &vao_);
    vao_ = 0;
    shader_.reset();
    doneCurrent();
}
void SpectrogramSurface::tools(QHBoxLayout* layout, QVBoxLayout* cameras) {
    auto* camera = new QComboBox;
    camera->setObjectName(QStringLiteral("surfaceProjection"));
    camera->addItems({QStringLiteral("Orthographic"), QStringLiteral("Perspective")});
    camera->setToolTip(QStringLiteral("Camera projection · keep the same scale at the focus point"));
    cameras->addWidget(camera);
    auto* pivot = new QComboBox;
    pivot->setObjectName(QStringLiteral("surfaceOrbitPivot"));
    pivot->setAccessibleName(QStringLiteral("Rotation center"));
    pivot->addItems({QStringLiteral("View center"), QStringLiteral("Selected point")});
    pivot->setToolTip(
        QStringLiteral("Rotation center for right drag and Q/E. Right-click the surface to select a point."));
    cameras->addWidget(pivot);
    connect(pivot, &QComboBox::activated, this, [this] { parentWidget()->setFocus(); });
    connect(pivot, &QComboBox::currentIndexChanged, this, [this](int index) {
        pointOrbit_ = index == 1;
        orbitPoint_.reset();
        update();
    });
    connect(camera, &QComboBox::activated, this, [this] { parentWidget()->setFocus(); });
    connect(camera, &QComboBox::currentIndexChanged, this, [this](int index) {
        perspective_ = index == 1;
        hit_.reset();
        update();
    });
    auto* scale = new QComboBox;
    scale->setObjectName(QStringLiteral("surfaceScale"));
    scale->addItems({QStringLiteral("Log (dBFS)"), QStringLiteral("Linear (% FS)")});
    layout->addWidget(new QLabel(QStringLiteral("Z scale")));
    layout->addWidget(scale);
    connect(scale, &QComboBox::activated, this, [this] { parentWidget()->setFocus(); });
    connect(scale, &QComboBox::currentIndexChanged, this, [this](int index) {
        linear_ = index == 1;
        update();
    });
    auto button = [&](const QString& title, auto action) {
        auto* b = new QPushButton(title);
        b->setFocusPolicy(Qt::NoFocus);
        layout->addWidget(b);
        connect(b, &QPushButton::clicked, this, action);
    };
    button(QStringLiteral("Fit Z"), [this] {
        if (peak_ > 0)
            top_ = peak_;
        update();
    });
    button(QStringLiteral("Full Z"), [this] {
        top_ = 1;
        update();
    });
    layout->addWidget(new QLabel(QStringLiteral("Height")));
    auto* heightControl = new QSlider(Qt::Horizontal);
    heightControl->setFocusPolicy(Qt::NoFocus);
    heightControl->setRange(1, 200);
    heightControl->setValue(100);
    heightControl->setMaximumWidth(115);
    layout->addWidget(heightControl);
    connect(heightControl, &QSlider::valueChanged, this, [this](int v) {
        relief_ = static_cast<float>(v) / 100.F;
        update();
    });
    button(QStringLiteral("Top"), [this] {
        yaw_ = 0;
        tilt_ = 90;
        zoom_ = 1;
        target_ = {.5F, .5F, .5F};
        orbitPoint_.reset();
        update();
    });
    button(QStringLiteral("Reset camera"), [this] { resetCamera(); });
    layout->addStretch();
    auto* help = new QLabel(QStringLiteral("Controls"));
    help->setToolTip(QStringLiteral(
        "Wheel: zoom camera at cursor\nMiddle drag / WASD: pan\nRight drag: orbit and tilt\n"
        "Right click: set pivot in Selected point mode\nQ / E: rotate\nMiddle double click: reset camera\n"
        "Left drag: select time\nShift + wheel: scroll time"));
    layout->addWidget(help);
}
void SpectrogramSurface::resetCamera() {
    yaw_ = -15;
    tilt_ = 50;
    zoom_ = 1;
    target_ = {.5F, .5F, .5F};
    orbitPoint_.reset();
    update();
}
void SpectrogramSurface::beginGrid(int columns, int rows) {
#ifdef IQSCOPE_PROFILING
    if (wheeltrace::enabled) {
        gridStartUs_ = wheeltrace::nowUs();
        ++gridSerial_;
        wheeltrace::log("WTRACE grid_begin t_us=%lld grid=%llu id=%llu cols=%d rows=%d", gridStartUs_,
              static_cast<qulonglong>(gridSerial_), static_cast<qulonglong>(wheeltrace::inputId), columns, rows);
    }
#endif
    cols_ = std::clamp(columns, 2, 1024);
    rows_ = std::clamp(rows, 2, 512);
    power_.assign(static_cast<size_t>(cols_) * static_cast<size_t>(rows_), -1.F);
}
void SpectrogramSurface::accumulate(int x, int y, float power) {
    if (x < 0 || x >= cols_ || y < 0 || y >= rows_ || !std::isfinite(power))
        return;
    auto& cell = power_[static_cast<size_t>(y) * static_cast<size_t>(cols_) + static_cast<size_t>(x)];
    cell = std::max(cell, power);
}
void SpectrogramSurface::publish() {
    peak_ = std::max(0.F, *std::max_element(power_.begin(), power_.end()));
#ifdef IQSCOPE_PROFILING
    if (wheeltrace::enabled) {
        const auto now = wheeltrace::nowUs();
        wheeltrace::log("WTRACE grid_end t_us=%lld grid=%llu id=%llu build_us=%lld", now,
              static_cast<qulonglong>(gridSerial_), static_cast<qulonglong>(wheeltrace::inputId), now - gridStartUs_);
    }
#endif
    dirty_ = true;
    update();
}
void SpectrogramSurface::describe(double first, double last, std::function<QString(double)> frequency,
                                  const QList<QRgb>& colors, SpectrogramLevels levels, double floor, bool sparse,
                                  std::optional<std::pair<double, double>> selection) {
    if (first_ != first || last_ != last) {
        orbitPoint_.reset();
        hit_.reset();
    }
    first_ = first;
    last_ = last;
    frequency_ = std::move(frequency);
    if (colors_ != colors) {
        colors_ = colors;
        paletteDirty_ = true;
    }
    low_ = levels.low;
    high_ = levels.high;
    floor_ = floor;
    sparse_ = sparse;
    selection_ = std::move(selection);
    update();
}
void SpectrogramSurface::initializeGL() {
    initializeOpenGLFunctions();
    const auto version = context()->format().version();
    if (context()->isOpenGLES() || version < qMakePair(3, 3))
        return;
    connect(context(), &QOpenGLContext::aboutToBeDestroyed, this, &SpectrogramSurface::release,
            Qt::DirectConnection);
    glGenVertexArrays(1, &vao_);
    glGenTextures(1, &texture_);
    glGenTextures(1, &palette_);
    dirty_ = paletteDirty_ = true;
    shader_ = std::make_unique<QOpenGLShaderProgram>();
    const char* vertex = R"glsl(#version 330 core
uniform sampler2D powerMap;
uniform mat4 transform;
uniform vec3 scaleZ;
uniform float floorDb;
out float level;
flat out int valid;
void main(){
    ivec2 dims=textureSize(powerMap,0);
    int cell=gl_VertexID/6;
    ivec2 base=ivec2(cell%(dims.x-1),cell/(dims.x-1));
    const ivec2 offsets[6]=ivec2[6](ivec2(0,0),ivec2(1,0),ivec2(1,1),ivec2(0,0),ivec2(1,1),ivec2(0,1));
    ivec2 pos=base+offsets[gl_VertexID%6];
    float p=texelFetch(powerMap,pos,0).r;
    valid=1;
    for(int i=0;i<4;i++)
        if(texelFetch(powerMap,base+ivec2(i%2,i/2),0).r<0.)valid=0;
    float db=max(floorDb,10.*log(max(p,1e-30))/log(10.));
    float h=scaleZ.z>0.?p/scaleZ.y:(db-scaleZ.x)/max(0.001,10.*log(scaleZ.y)/log(10.)-scaleZ.x);
    gl_Position=transform*vec4(vec2(pos)/vec2(dims-1),clamp(h,0.,1.),1.);
    level=clamp((db-floorDb)/(-floorDb),0.,1.);
})glsl";
    const char* fragment = R"glsl(#version 330 core
uniform sampler2D colors;
in float level;
flat in int valid;
out vec4 result;
void main(){
    if(valid==0) discard;
    result=texelFetch(colors,ivec2(1+int(round(level*254.)),0),0);
})glsl";
    if (!shader_->addShaderFromSourceCode(QOpenGLShader::Vertex, vertex) ||
        !shader_->addShaderFromSourceCode(QOpenGLShader::Fragment, fragment) || !shader_->link()) {
        qWarning() << shader_->log();
        shader_.reset();
    }
}
QMatrix4x4 SpectrogramSurface::projection() const {
    QMatrix4x4 m;
    const float w = static_cast<float>(std::max(width() - 152, 1));
    const float h = static_cast<float>(std::max(height() - 105, 1));
    // Use one reference scale for all angles. Refitting the rotated bounding
    // box on every drag made the camera appear to zoom during the orbit.
    constexpr float depth = 0.62F;
    const float z = 0.34F * relief_;
    const float fit = std::min(w / 1.13F, h / 1.08F);
    m.scale(2.F * fit * zoom_ / static_cast<float>(std::max(1, width())),
            2.F * fit * zoom_ / static_cast<float>(std::max(1, height())), 1);
    // At camera-space z = 0 both projections have exactly the same pixel scale.
    // The perspective eye is 2.3 plot widths away from the focus plane.
    if (perspective_)
        m(3, 2) = -1.F / 2.3F;
    m(2, 2) = -.38F;
    m.rotate(tilt_ - 90.F, 1, 0, 0);
    m.rotate(yaw_, 0, 0, 1);
    m.scale(1, depth, z);
    m.translate(-target_);
    return m;
}
QPointF SpectrogramSurface::screen(double x, double y, double z) const {
    const auto point =
        projection().map(QVector3D(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)));
    return {(1. + point.x()) * width() / 2., (1. - point.y()) * height() / 2.};
}
QVector3D SpectrogramSurface::unproject(QPointF pixel, float depth) const {
    return projection().inverted().map(QVector3D(static_cast<float>(2 * pixel.x() / width() - 1),
                                                 static_cast<float>(1 - 2 * pixel.y() / height()), depth));
}
QPointF SpectrogramSurface::dataPoint(QPointF pixel) const {
    if (hit_ && pixel == cursor_)
        return *hit_;
    const auto a = unproject(pixel, -.01F);
    const auto d = unproject(pixel, .01F) - a;
    if (std::abs(d.z()) < 1.e-6F)
        return a.toPointF();
    return (a - d * (a.z() / d.z())).toPointF();
}
void SpectrogramSurface::moveCamera(QPointF pixels) {
    if (!pixels.isNull()) {
        const auto next = unproject(QPointF(width() * .5, height() * .5) - pixels, 0);
        // An orbit can put one coordinate beyond the pan limit. Permit
        // motion back into the plot and along the other axes in that case.
        for (int i = 0; i < 3; ++i) {
            const float bound = i == 0 ? 1.F : i == 1 ? 1.5F : 2.F / relief_;
            target_[i] =
                std::clamp(next[i], std::min(.5F - bound, target_[i]), std::max(.5F + bound, target_[i]));
        }
        hit_.reset();
    }
    update();
}

void SpectrogramSurface::orbit(OrbitDelta delta) {
    // Preserve the pivot's screen position and depth for both input devices.
    const auto anchor = orbitPoint_.value_or(target_);
    const auto previous = projection().map(anchor);
    yaw_ = std::remainder(yaw_ + delta.yaw, 360.F);
    tilt_ = std::clamp(tilt_ + delta.tilt, 7.F, 90.F);
    if (orbitPoint_)
        target_ += anchor - projection().inverted().map(previous);
    hit_.reset();
    update();
}

bool SpectrogramSurface::wheel(QWheelEvent* event) {
    // Consume these combinations before the shared 2D canvas can zoom the STFT grid.
    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier))
        return true;
    if (event->modifiers() != Qt::NoModifier)
        return false;
    // The native path already applies each detent, even when Qt delivers
    // one summed delta before the corresponding XI button notifications.
    if (!wheelFilter_)
        zoomAt(event->position(), event->angleDelta().y() / 120.);
    return true;
}

void SpectrogramSurface::zoomAt(QPointF position, double steps) {
    const float next = std::clamp(zoom_ * static_cast<float>(std::pow(1.2, steps)), .5F, 12.F);
    const auto center = QPointF(width() * .5, height() * .5);
    const auto anchor = position - center;
    const auto ratio = next / zoom_;
#ifdef IQSCOPE_PROFILING
    if (wheeltrace::enabled)
        wheeltrace::log("WTRACE camera t_us=%lld id=%llu old=%.6f new=%.6f limit=%d",
              wheeltrace::nowUs(), static_cast<qulonglong>(wheeltrace::inputId),
              static_cast<double>(zoom_), static_cast<double>(next), next == .5F || next == 12.F);
#endif
    zoom_ = next;
    moveCamera(anchor * (1 - ratio));
}

bool SpectrogramSurface::mouse(QMouseEvent* event) {
    if (event->type() == QEvent::MouseButtonPress &&
        (event->button() == Qt::RightButton || event->button() == Qt::MiddleButton)) {
        panning_ = event->button() == Qt::MiddleButton;
        drag_ = event->position();
        if (!panning_ && pointOrbit_) {
            // A press may precede the first hover paint at this pixel.
            if (!hit_ || cursor_ != *drag_) {
                cursor_ = *drag_;
                hit_.reset();
                // QOpenGLWidget may defer repaint until the next composition.
                // Force a fresh depth pick before processing any drag deltas.
                (void)grabFramebuffer();
            }
            if (hit_) {
                orbitPoint_ = pickedPosition_;
                update();
            }
        }
        parentWidget()->setCursor(panning_ ? Qt::ClosedHandCursor : Qt::SizeAllCursor);
        return true;
    }
    if (event->type() == QEvent::MouseButtonRelease && drag_ &&
        event->button() == (panning_ ? Qt::MiddleButton : Qt::RightButton)) {
        drag_.reset();
        parentWidget()->unsetCursor();
        return true;
    }
    if (event->type() == QEvent::MouseMove) {
        hit_.reset();
        cursor_ = event->position();
        if (drag_) {
            const auto movement = cursor_ - *drag_;
            if (panning_)
                moveCamera(movement);
            else {
                orbit({.yaw = static_cast<float>(movement.x()) * .35F,
                       .tilt = static_cast<float>(movement.y()) * .35F});
            }
            drag_ = cursor_;
        }
        update();
    }
    return drag_.has_value();
}

void SpectrogramSurface::stopMotion() {
    cursor_ = {-1, -1};
    hit_.reset();
    keys_.clear();
    motion_.stop();
    drag_.reset();
    parentWidget()->unsetCursor();
}

bool SpectrogramSurface::eventFilter(QObject* receiver, QEvent* event) {
    if (isVisible() && receiver == QApplication::focusWidget() && !QApplication::activePopupWidget() &&
        !QApplication::activeModalWidget() &&
        (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) &&
        key(static_cast<QKeyEvent*>(event))) {
        event->accept();
        return true;
    }
    return QOpenGLWidget::eventFilter(receiver, event);
}

bool SpectrogramSurface::key(QKeyEvent* event) {
    const int code = shortcutKey(*event);
    if (code != Qt::Key_W && code != Qt::Key_A && code != Qt::Key_S && code != Qt::Key_D &&
        code != Qt::Key_Q && code != Qt::Key_E)
        return false;
    if (event->type() == QEvent::KeyRelease) {
        if (!event->isAutoRepeat() && keys_.contains(code)) {
            if (clock_.elapsed() > 0)
                advanceCamera();
            keys_.remove(code);
        }
        if (keys_.isEmpty())
            motion_.stop();
        return true;
    }
    if (event->modifiers() != Qt::NoModifier || !isVisible())
        return false;
    if (!event->isAutoRepeat()) {
        keys_.insert(code);
        if (!motion_.isActive()) {
            clock_.start();
            motion_.start();
        }
    }
    return true;
}

void SpectrogramSurface::advanceCamera() {
    const double seconds = static_cast<double>(std::min<qint64>(clock_.restart(), 75)) * .001;
    const auto axis = [this](int a, int b) { return int(keys_.contains(a)) - int(keys_.contains(b)); };
    const QPointF direction(axis(Qt::Key_A, Qt::Key_D), axis(Qt::Key_W, Qt::Key_S));
    const auto turn = axis(Qt::Key_E, Qt::Key_Q);
    if (turn)
        orbit({.yaw = static_cast<float>(seconds * 85 * turn), .tilt = 0.F});
    moveCamera(direction *
               (seconds * height() * .65 / std::max(1., std::hypot(direction.x(), direction.y()))));
}

void SpectrogramSurface::pick() {
    hit_.reset();
    hint_.clear();
    if (!rect().contains(cursor_.toPoint()) || !frequency_)
        return;
    const auto scale = devicePixelRatioF();
    float depth = 1;
    glReadPixels(qRound(cursor_.x() * scale), qRound((height() - cursor_.y()) * scale) - 1, 1, 1,
                 GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
    if (depth >= 1)
        return;
    const auto pt = unproject(cursor_, depth * 2 - 1);
    pickedPosition_ = pt;
    const int x = std::clamp(qRound(pt.x() * static_cast<float>(cols_ - 1)), 0, cols_ - 1);
    const int y = std::clamp(qRound(pt.y() * static_cast<float>(rows_ - 1)), 0, rows_ - 1);
    const auto p = power_[static_cast<size_t>(y) * static_cast<size_t>(cols_) + static_cast<size_t>(x)];
    if (p < 0)
        return;
    hit_ = QPointF(pt.x(), pt.y());
    hint_ = QStringLiteral("%1 s   ·   %2   ·   %3 dBFS   ·   %4% FS   ·   Δt %5 s")
                .arg(std::lerp(first_, last_, pt.x()), 0, 'f', 6)
                .arg(frequency_(pt.y()))
                .arg(p > 0 ? QString::number(10 * std::log10(p), 'f', 2) : QStringLiteral("−∞"))
                .arg(100. * p, 0, 'g', 5)
                .arg((last_ - first_) / cols_, 0, 'g', 4);
}
void SpectrogramSurface::paintGL() {
#ifdef IQSCOPE_PROFILING
    if (wheeltrace::enabled) {
        paintStartUs_ = wheeltrace::nowUs();
        ++paintSerial_;
        paintedInput_ = wheeltrace::inputId;
        paintedGrid_ = gridSerial_;
        wheeltrace::log("WTRACE paint_begin t_us=%lld frame=%llu grid=%llu id=%llu upload=%d zoom=%.6f",
              paintStartUs_, static_cast<qulonglong>(paintSerial_), static_cast<qulonglong>(paintedGrid_),
              static_cast<qulonglong>(paintedInput_), dirty_, static_cast<double>(zoom_));
    }
    const auto finishTrace = qScopeGuard([this] {
        if (wheeltrace::enabled) {
            const auto now = wheeltrace::nowUs();
            wheeltrace::log("WTRACE paint_end t_us=%lld frame=%llu paint_us=%lld", now,
                  static_cast<qulonglong>(paintSerial_), now - paintStartUs_);
        }
    });
#endif
    glClearColor(.07F, .095F, .135F, 1.F);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!shader_ || !cols_ || colors_.size() != 256) {
        QPainter p(this);
        p.setPen(Qt::white);
        p.drawText(rect(), Qt::AlignCenter,
                   shader_ ? QStringLiteral("Waiting for STFT…") : QStringLiteral("OpenGL 3.3 required"));
        return;
    }
    QPainter p(this);
    p.beginNativePainting();
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(vao_);
    shader_->bind();
    auto bind = [this](GLuint id, GLenum slot) {
        glActiveTexture(slot);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    };
    bind(texture_, GL_TEXTURE0);
    if (dirty_) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, cols_, rows_, 0, GL_RED, GL_FLOAT, power_.data());
        dirty_ = false;
    }
    bind(palette_, GL_TEXTURE1);
    if (paletteDirty_) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_BGRA, GL_UNSIGNED_BYTE, colors_.constData());
        paletteDirty_ = false;
    }
    shader_->setUniformValue("transform", projection());
    shader_->setUniformValue("powerMap", 0);
    shader_->setUniformValue("colors", 1);
    shader_->setUniformValue("floorDb", static_cast<float>(floor_));
    shader_->setUniformValue(
        "scaleZ", QVector3D(static_cast<float>(std::min(low_, static_cast<int>(10 * std::log10(top_)) - 1)),
                            top_, linear_ ? 1.F : 0.F));
#ifdef IQSCOPE_PROFILING
    const auto drawStart = wheeltrace::enabled ? wheeltrace::nowUs() : 0;
#endif
    glDrawArrays(GL_TRIANGLES, 0, 6 * (cols_ - 1) * (rows_ - 1));
#ifdef IQSCOPE_PROFILING
    const auto drawEnd = wheeltrace::enabled ? wheeltrace::nowUs() : 0;
#endif
    glBindVertexArray(0);
    shader_->release();
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_DEPTH_TEST);
#ifdef IQSCOPE_PROFILING
    const auto pickStart = wheeltrace::enabled ? wheeltrace::nowUs() : 0;
#endif
    pick();
#ifdef IQSCOPE_PROFILING
    if (wheeltrace::enabled) {
        const auto now = wheeltrace::nowUs();
        wheeltrace::log("WTRACE gl t_us=%lld frame=%llu draw_call_us=%lld pick_us=%lld cols=%d rows=%d",
              now, static_cast<qulonglong>(paintSerial_), drawEnd - drawStart, now - pickStart, cols_, rows_);
    }
#endif
    p.endNativePainting();
    labels(p);
}
void SpectrogramSurface::labels(QPainter& p) {
    p.setRenderHint(QPainter::Antialiasing);
    auto label = [&](QPointF at, const QString& s, QColor color = Qt::white) {
        auto box = p.fontMetrics().boundingRect(s).adjusted(-5, -3, 5, 3);
        box.moveCenter(at.toPoint());
        box.moveLeft(std::clamp(box.left(), 2, std::max(2, width() - box.width() - 2)));
        box.moveTop(std::clamp(box.top(), 2, std::max(2, height() - box.height() - 2)));
        p.fillRect(box, QColor(14, 21, 31, 215));
        p.setPen(color);
        p.drawText(box, Qt::AlignCenter, s);
    };
    p.setPen(QColor(150, 178, 208, 130));
    for (const double i : {0., 1.}) {
        p.drawLine(screen(i, 0, 0), screen(i, 1, 0));
        p.drawLine(screen(0, i, 0), screen(1, i, 0));
    }
    const double near = std::abs(yaw_) > 90 ? 1 : 0;
    const double side = yaw_ > 0 ? 1 : 0;
    for (int i = 0; i <= 4; ++i) {
        const double f = i / 4.;
        label(screen(f, near, 0) + QPointF(0, 17),
              QString::number(std::lerp(first_, last_, f), 'g', 7) + QStringLiteral(" s"));
        if (i > 0 && i < 4)
            label(screen(1 - side, f, 0) + QPointF(side > 0 ? -54 : 54, 0), frequency_(f));
    }
    const double maxDb = 10. * std::log10(top_);
    const double minDb = std::min<double>(low_, static_cast<int>(maxDb) - 1);
    if (tilt_ < 85) {
        p.setPen(QColor(185, 207, 230));
        p.drawLine(screen(side, near, 0), screen(side, near, 1));
        for (double t : {0., 0.5, 1.}) {
            if (t == .5 && std::abs(screen(side, near, 1).y() - screen(side, near, 0).y()) < 52)
                continue;
            const auto value =
                linear_ ? QString::number(100. * top_ * t, 'g', 4) + QStringLiteral("% FS")
                        : QString::number(std::lerp(minDb, maxDb, t), 'f', 1) + QStringLiteral(" dBFS");
            label(screen(side, near, t) + QPointF(side > 0 ? 45 : -45, -8), value);
        }
    }
    if (selection_) {
        const auto [a, b] = *selection_;
        const QColor cyan(69, 215, 249);
        for (double x : {a, b}) {
            if (x < 0 || x > 1)
                continue;
            QPolygonF plane{screen(x, 0, 0), screen(x, 1, 0), screen(x, 1, 1), screen(x, 0, 1)};
            p.setPen(cyan);
            p.setBrush(QColor(51, 203, 240, 44));
            p.drawPolygon(plane);
        }
        if (a <= 1 && b >= 0)
            label(screen(std::clamp((a + b) / 2., 0., 1.), .5, 1),
                  QStringLiteral("Δ %1 s").arg((b - a) * (last_ - first_), 0, 'f', 6), cyan);
    }
    if (orbitPoint_) {
        const auto& point = *orbitPoint_;
        const auto pixel = screen(point.x(), point.y(), point.z());
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(12, 18, 26), 4));
        p.drawEllipse(pixel, 6., 6.);
        p.setPen(QPen(QColor(255, 221, 100), 2));
        p.drawEllipse(pixel, 6., 6.);
        p.setBrush(Qt::white);
        p.drawEllipse(pixel, 1.5, 1.5);
    }
    if (pointOrbit_ && !orbitPoint_) {
        label({width() * .5, height() - 43.},
              QStringLiteral("Right-click the surface to select a rotation center"));
    }
    if (sparse_)
        label({width() / 2., 18}, QStringLiteral("Sparse overview · short signals may be missed"),
              QColor(255, 205, 114));
    if (!hint_.isEmpty())
        label({width() / 2., height() - 16.}, hint_, QColor(87, 218, 255));
    const auto caption = QStringLiteral("Color   %1 … %2 dBFS").arg(low_).arg(high_);
    label({width() - 100., 18}, caption);
    for (int i = 0; i < 160; ++i) {
        const auto db = std::lerp(double(low_), double(high_), i / 159.);
        p.setPen(QColor::fromRgb(colors_.at(1 + qRound(254 * (db - floor_) / -floor_))));
        p.drawLine(width() - 180 + i, 31, width() - 180 + i, 37);
    }
}
} // namespace iqscope::app
