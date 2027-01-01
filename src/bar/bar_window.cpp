#include "bar/bar_window.h"

#include "app/alerts.h"
#include "bar/app_bars.h"
#include "bar/auto_hide.h"
#include "bar/bar_context.h"
#include "bar/geometry.h"
#include "bar/maximized.h"
#include "bar/themes.h"
#include "config/widget_files.h"
#include "core/paths.h"
#include "core/settings.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QScreen>

namespace {

constexpr int SCREENSHOT_MARGIN = 10;
constexpr int TRIM_DELAY = 0;

UINT appBarEdge(const QString &edge)
{
    return edge == u"top"_s ? ABE_TOP : edge == u"bottom"_s ? ABE_BOTTOM : edge == u"left"_s ? ABE_LEFT : ABE_RIGHT;
}

// Whether a QML binding or handler is connected to the signal of this property
bool isRead(const QObject *object, const char *signal)
{
    struct Access : QObject
    {
        using QObject::receivers;
    };
    return (object->*&Access::receivers)(signal) > 0;
}

} // namespace

BarWindow::BarWindow(QQmlEngine *engine, const QString &name, QScreen *screen, const BarConfig &config,
                     const Revisions &revisions)
    : m_engine(engine)
    , m_name(name)
    , m_screen(screen)
    , m_config(config)
    , m_revisions(revisions)
    , m_animator(new BarAnimator(this))
{
    m_trim.setSingleShot(true);
    m_trim.setInterval(TRIM_DELAY);
    connect(&m_trim, &QTimer::timeout, engine, &QQmlEngine::trimComponentCache);

    Qt::WindowFlags flags = Qt::Tool | Qt::FramelessWindowHint;
    flags.setFlag(Qt::WindowStaysOnTopHint, config.alwaysOnTop);
    setFlags(flags);
    setTitle(QString::fromLatin1(settings::BAR_TITLE));
    setScreen(screen);
    setColor(Qt::transparent);
    connect(this, &QWindow::widthChanged, this, &BarWindow::fitItem);
    connect(this, &QWindow::heightChanged, this, &BarWindow::fitItem);
    updateFile();
    loadFirst();

    QQuickWindow::create();
    m_handle = reinterpret_cast<HWND>(winId());
    reposition();
    if (config.backdrop) {
        if (win::hostBackdropSupported())
            m_backdrop = win::BackdropWindow::create(this);
        else
            qWarning().noquote() << u"Bar %1 has no blur: its backdrop needs Windows 11"_s.arg(name);
        fitBackdrop();
    }
    if (hidesOnFullscreen() || config.reserveSpace)
        AppBars::instance()->add(this);
    updateAppBar();
    if (config.autoHide == u"always"_s)
        setAutoHide(true);
    maximizedChanged();
    connect(screen, &QScreen::geometryChanged, this, &BarWindow::screenChanged, Qt::QueuedConnection);
    m_animator->show(true);
}

BarWindow::~BarWindow()
{
    AppBars::instance()->remove(this);
    if (m_followsMaximized)
        MaximizedWindows::instance()->unfollow(this);
    m_animator->stop();
    delete m_autoHide;
    m_autoHide = nullptr;
    removeAppBar();
    delete m_backdrop;
    m_backdrop = nullptr;
    // Prevents QML warnings from widgets while the bar is deleted
    if (m_item != nullptr)
        m_item->setParentItem(nullptr);
    // Windows also destroys the popup windows owned by this window, so Qt has to delete them first
    delete m_item;
}

QString BarWindow::builtinFile()
{
    return paths::qmlDir() + u"/Yasb/Bar/Bar.qml"_s;
}

void BarWindow::updateFile()
{
    const QString &layout = m_config.layout;
    m_file = layout.isEmpty() || layout.compare(u"default"_s, Qt::CaseInsensitive) == 0
                 ? builtinFile()
                 : themes::configFile(layout, paths::layoutsDir());
}

BarWindow::Created BarWindow::create(const QString &path)
{
    if (!QFileInfo(path).isFile())
        return {.errors = {u"%1 does not exist"_s.arg(QDir::toNativeSeparators(path))}};
    auto context = std::make_unique<BarContext>(this);
    QQmlComponent component(m_engine, m_revisions.url(path));
    std::unique_ptr<QObject> created;
    if (!component.isError())
        created.reset(
            component.createWithInitialProperties({{u"context"_s, QVariant::fromValue<QObject *>(context.get())}}));
    QStringList errors;
    for (const QQmlError &error : component.errors())
        errors.append(error.toString());
    auto *item = qobject_cast<QQuickItem *>(created.get());
    if (errors.isEmpty() && (item == nullptr || !item->property("slotNames").isValid()))
        errors.append(u"%1 is not a bar, its root must be Bar or BarBase from 'import Yasb.Bar'"_s.arg(
            QDir::toNativeSeparators(path)));
    if (!errors.isEmpty()) {
        // The QML item uses the context, so it has to be deleted first
        created.reset();
        return {.errors = errors};
    }
    created.release();
    return {item, context.release(), {}};
}

void BarWindow::showItem(const Created &created, const QString &path)
{
    QQuickItem *const oldItem = m_item;
    BarContext *const oldContext = m_context;
    m_item = created.item;
    m_context = created.context;
    m_shownFile = path;
    m_item->setParentItem(contentItem());
    if (m_config.length.unit == BarLength::Unit::Auto) {
        connect(m_item, m_config.vertical() ? &QQuickItem::implicitHeightChanged : &QQuickItem::implicitWidthChanged,
                this, &BarWindow::fitItem);
    }
    if (m_item->property("edgeRadius").isValid())
        connect(m_item, SIGNAL(edgeRadiusChanged()), this, SLOT(repositionForEdge()));
    connect(m_item, SIGNAL(backdropShapesChanged()), this, SLOT(fitBackdrop()));
    connect(m_item, SIGNAL(backdropPathChanged()), this, SLOT(fitBackdrop()));
    if (oldItem != nullptr) {
        disconnect(oldItem, nullptr, this, nullptr);
        oldItem->setParentItem(nullptr);
        oldItem->deleteLater();
    }
    if (oldContext != nullptr)
        oldContext->deleteLater();
    m_trim.start();
    warnAboutMissingSlots();
    followMaximized();
}

void BarWindow::loadFirst()
{
    Created created = create(m_file);
    QString path = m_file;
    if (created.item == nullptr && m_file != builtinFile()) {
        const QString details = created.errors.join(u'\n');
        qCritical().noquote() << u"Bar %1 could not load %2, using the built-in bar:\n%3"_s.arg(m_name, m_file,
                                                                                                details);
        showAlert(u"Failed to load the layout of bar '%1'"_s.arg(m_name),
                  u"YASB is showing its built-in bar instead."_s, details);
        path = builtinFile();
        created = create(path);
    }
    for (const QString &error : std::as_const(created.errors))
        qCritical().noquote() << u"Bar %1: %2"_s.arg(m_name, error);
    if (created.item != nullptr)
        showItem(created, path);
}

bool BarWindow::rebuild()
{
    Created created = create(m_file);
    const QStringList errors = created.errors;
    QString path = m_file;
    if (created.item == nullptr && m_shownFile == builtinFile() && m_file != builtinFile()) {
        path = builtinFile();
        created = create(path);
    }
    if (created.item == nullptr) {
        const QString details = errors.join(u'\n');
        qCritical().noquote() << u"Bar %1 kept its current content, %2 could not be loaded:\n%3"_s.arg(m_name, m_file,
                                                                                                       details);
        showAlert(u"Failed to reload the layout of bar '%1'"_s.arg(m_name),
                  u"The bar keeps the version it shows now."_s, details);
        return false;
    }
    showItem(created, path);
    reposition();
    qInfo().noquote() << u"Bar %1 reloaded %2"_s.arg(m_name, QDir::toNativeSeparators(path));
    return true;
}

bool BarWindow::reload(const QSet<QString> &changed)
{
    if (m_context != nullptr && !changed.contains(paths::key(m_file)) && !changed.intersects(m_context->widgetKeys())
        && !widgetFilesChanged()) {
        m_context->updateTheme();
        reposition();
        qInfo().noquote() << u"Bar %1 reloaded its theme"_s.arg(m_name);
        return false;
    }
    return rebuild();
}

void BarWindow::applyConfig(const BarConfig &config)
{
    const BarConfig old = std::exchange(m_config, config);
    rebuild();
    if (old.edge != config.edge || old.thickness != config.thickness || old.margin != config.margin)
        screenChanged();
}

bool BarWindow::uses(const QSet<QString> &keys) const
{
    return keys.contains(paths::key(m_file))
           || (m_context != nullptr
               && (keys.contains(m_context->themeKey()) || keys.intersects(m_context->widgetKeys())));
}

bool BarWindow::widgetFilesChanged() const
{
    if (m_context == nullptr)
        return false;
    QSet<QString> current;
    for (const QList<WidgetFile> &files : widgets::ofBar(m_config)) {
        for (const WidgetFile &file : files)
            current.insert(paths::key(file.path));
    }
    return current != m_context->widgetKeys();
}

void BarWindow::warnAboutMissingSlots() const
{
    const QStringList slotNames = m_item->property("slotNames").toStringList();
    for (const auto &[slot, names] : m_config.widgets) {
        if (!slotNames.contains(slot))
            qWarning().noquote() << u"Bar %1 has no slot '%2' in %3, so its widgets are not shown: %4"_s.arg(
                m_name, slot, QDir::toNativeSeparators(m_shownFile), names.join(u", "_s));
    }
}

int BarWindow::contentLength() const
{
    if (!m_item)
        return 0;
    return qCeil(m_config.vertical() ? m_item->implicitHeight() : m_item->implicitWidth());
}

bool BarWindow::fitsContent() const
{
    // Island bars always use the full length of the screen edge, so auto is ignored
    return m_config.length.unit == BarLength::Unit::Auto && (!m_item || !m_item->property("edgeRadius").isValid());
}

int BarWindow::edgeOverhang(const QRect &bar, const QRect &screen) const
{
    // The curves at the ends of an island must not reserve screen space if the bar has an automatic length
    if (fitsContent() || !m_item)
        return 0;
    const bool spans = m_config.vertical() ? bar.top() == screen.top() && bar.height() == screen.height()
                                           : bar.left() == screen.left() && bar.width() == screen.width();
    return spans ? qCeil(m_item->property("edgeRadius").toReal()) : 0;
}

void BarWindow::reposition()
{
    const QRect screen = m_screen->geometry();
    // A bar with automatic length is animated inside a window with the full length of the screen edge. The window must
    // not be resized or moved while the bar slides or its content changes.
    const int length = m_config.length.unit == BarLength::Unit::Auto
                           ? (m_config.vertical() ? screen.height() : screen.width())
                           : contentLength();
    QRect geometry = barGeometry(m_config, screen, barLength(m_config, screen, length));
    m_overhang = edgeOverhang(geometry, screen);
    if (m_config.edge == u"top"_s)
        geometry.adjust(0, 0, 0, m_overhang);
    else if (m_config.edge == u"bottom"_s)
        geometry.adjust(0, -m_overhang, 0, 0);
    else if (m_config.edge == u"left"_s)
        geometry.adjust(0, 0, m_overhang, 0);
    else
        geometry.adjust(-m_overhang, 0, 0, 0);
    setGeometry(geometry);
    fitItem();
    updateMask();
}

void BarWindow::fitItem()
{
    if (!m_item)
        return;
    const bool vertical = m_config.vertical();
    const int available = vertical ? height() : width();
    int length = available, offset = 0;
    if (fitsContent()) {
        length = std::max(0, std::min(contentLength(), available));
        if (m_config.align == u"center"_s)
            offset = (available - length) / 2;
        else if (m_config.align == u"right"_s || m_config.align == u"bottom"_s)
            offset = available - length;
    }
    if (vertical) {
        m_item->setPosition(QPointF(m_config.edge == u"right"_s ? m_overhang : 0, offset));
        m_item->setSize(QSizeF(std::max(0, width() - m_overhang), length));
    } else {
        m_item->setPosition(QPointF(offset, m_config.edge == u"bottom"_s ? m_overhang : 0));
        m_item->setSize(QSizeF(length, std::max(0, height() - m_overhang)));
    }
    fitBackdrop();
    if (m_overhang > 0)
        updateMask();
}

void BarWindow::fitBackdrop()
{
    if (m_backdrop == nullptr || !m_item)
        return;
    QVariant value = m_item->property("backdropShapes");
    if (value.canConvert<QJSValue>())
        value = value.value<QJSValue>().toVariant();
    QList<win::BackdropShape> shapes;
    bool valid = value.typeId() == QMetaType::QVariantList;
    for (const QVariant &entry : value.toList()) {
        const QVariantMap map = entry.toMap();
        qreal numbers[5];
        static const QString keys[] = {u"x"_s, u"y"_s, u"width"_s, u"height"_s, u"radius"_s};
        for (int index = 0; index < 5 && valid; ++index) {
            const QVariant number = map.value(keys[index]);
            numbers[index] = number.toReal(&valid);
        }
        if (!valid)
            break;
        shapes.append({QRectF(numbers[0], numbers[1], numbers[2], numbers[3]), numbers[4]});
    }
    if (!valid) {
        qWarning().noquote() << u"Bar %1 has invalid backdropShapes, so it has no blur"_s.arg(m_name);
        shapes.clear();
    }
    m_backdrop->setShapes(QRectF(m_item->position(), m_item->size()), shapes,
                          m_item->property("backdropPath").toString());
}

void BarWindow::updateMask()
{
    if (m_overhang == 0) {
        if (!mask().isEmpty())
            setMask(QRegion());
        return;
    }
    // Transparent pixels of this window still receive clicks. Exclude the area next to the bar that only exists for the
    // curves, except for the two corners that contain them.
    const int size = m_overhang;
    const QString &edge = m_config.edge;
    QRegion region;
    if (m_config.vertical()) {
        const int strip = edge == u"right"_s ? 0 : width() - size;
        region = QRegion(edge == u"right"_s ? size : 0, 0, width() - size, height());
        region += QRect(strip, 0, size, size);
        region += QRect(strip, height() - size, size, size);
    } else {
        const int strip = edge == u"bottom"_s ? 0 : height() - size;
        region = QRegion(0, edge == u"bottom"_s ? size : 0, width(), height() - size);
        region += QRect(0, strip, size, size);
        region += QRect(width() - size, strip, size, size);
    }
    if (region != mask())
        setMask(region);
}

void BarWindow::screenChanged()
{
    reposition();
    if (hasAppBar())
        updateAppBar();
    if (m_autoHide != nullptr)
        m_autoHide->placeZone();
    maximizedChanged();
}

void BarWindow::followMaximized()
{
    const bool wanted = (m_config.autoHide == u"maximized"_s && !m_config.reserveSpace)
                        || isRead(m_item, SIGNAL(hasMaximizedWindowChanged()));
    MaximizedWindows *const windows = MaximizedWindows::instance();
    if (wanted && !m_followsMaximized) {
        connect(windows, &MaximizedWindows::changed, this, &BarWindow::maximizedChanged);
        windows->follow(this);
    } else if (!wanted && m_followsMaximized) {
        disconnect(windows, nullptr, this, nullptr);
        windows->unfollow(this);
    }
    m_followsMaximized = wanted;
    maximizedChanged();
}

void BarWindow::maximizedChanged()
{
    // Use the nearest monitor, because the bar can be outside of its screen while it slides
    const bool maximized = m_followsMaximized && m_handle != nullptr
                           && MaximizedWindows::instance()->isOn(MonitorFromWindow(m_handle, MONITOR_DEFAULTTONEAREST));
    if (m_item && m_item->property("hasMaximizedWindow").toBool() != maximized)
        m_item->setProperty("hasMaximizedWindow", maximized);
    if (maximized == m_hasMaximized)
        return;
    m_hasMaximized = maximized;
    if (m_config.autoHide != u"maximized"_s || m_config.reserveSpace)
        return;
    if (maximized) {
        m_hidByItself = m_autoHide != nullptr;
        setAutoHide(true);
    } else if (!m_hidByItself) {
        setAutoHide(false);
    }
}

void BarWindow::setAutoHide(bool enabled)
{
    if (enabled == (m_autoHide != nullptr))
        return;
    if (enabled) {
        removeAppBar();
        m_autoHide = new AutoHide(this);
    } else {
        delete m_autoHide;
        m_autoHide = nullptr;
        updateAppBar();
        if (!isVisible())
            showBar();
    }
    if (m_context != nullptr)
        emit m_context->autoHideChanged();
}

void BarWindow::updateAppBar()
{
    const BarMargin &margin = m_config.margin;
    const int across = m_config.vertical() ? margin.left + margin.right : margin.top + margin.bottom;
    m_appBar.add(m_handle, appBarEdge(m_config.edge), m_config.thickness + across, m_screen, m_config.reserveSpace,
                 m_config.alwaysOnTop);
    qInfo().noquote() << u"Bar %1 is on screen %2 [thickness %3px, scale %4]"_s.arg(m_name, m_screen->name())
                             .arg(m_config.thickness)
                             .arg(m_screen->devicePixelRatio());
}

void BarWindow::removeAppBar()
{
    m_appBar.remove();
}

void BarWindow::reclaimSpace()
{
    m_appBar.reclaim();
}

void BarWindow::showBar()
{
    m_animator->show();
}

void BarWindow::hideBar()
{
    m_animator->hide();
}

void BarWindow::runAction(const QString &action)
{
    const bool managesSpace = m_config.reserveSpace && m_autoHide == nullptr;
    if (action == u"show"_s || (action == u"toggle"_s && !isVisible())) {
        showBar();
        if (managesSpace && !hasAppBar())
            updateAppBar();
    } else {
        if (managesSpace)
            removeAppBar();
        hideBar();
    }
}

void BarWindow::saveScreenshot()
{
    QRect area = m_screen->geometry();
    const QPoint origin = area.topLeft();
    const QRect bar = geometry();
    const QString &edge = m_config.edge;
    if (edge == u"top"_s)
        area.setBottom(bar.bottom() + SCREENSHOT_MARGIN);
    else if (edge == u"bottom"_s)
        area.setTop(bar.top() - SCREENSHOT_MARGIN);
    else if (edge == u"left"_s)
        area.setRight(bar.right() + SCREENSHOT_MARGIN);
    else
        area.setLeft(bar.left() - SCREENSHOT_MARGIN);
    area.translate(-origin);
    const QPixmap shot = m_screen->grabWindow(0, area.x(), area.y(), area.width(), area.height());
    const QString folder = QDir::homePath() + u"/Pictures/YASB_Screenshots"_s;
    const QString path = u"%1/yasb_bar_%2_%3.png"_s.arg(folder, m_name,
                                                        QDateTime::currentDateTime().toString(u"yyyyMMdd_HHmmss"_s));
    if (QDir().mkpath(folder) && shot.save(path, "PNG"))
        qInfo().noquote() << "Saved a screenshot of bar" << m_name << "to" << QDir::toNativeSeparators(path);
    else
        qCritical().noquote() << "Failed to save a screenshot of bar" << m_name << "to" << path;
}

void BarWindow::mousePressEvent(QMouseEvent *event)
{
    emit pressed(event->position());
    QQuickWindow::mousePressEvent(event);
}
