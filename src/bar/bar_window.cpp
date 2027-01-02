#include "bar/bar_window.h"

#include "app/alerts.h"
#include "bar/app_bars.h"
#include "bar/auto_hide.h"
#include "bar/geometry.h"
#include "bar/maximized.h"
#include "core/paths.h"

#include <QDir>
#include <QQmlEngine>
#include <QScreen>
#include <QTimer>

BarWindow::BarWindow(QQmlEngine *engine, const QString &name, QScreen *screen, const BarConfig &config,
                     const Revisions &revisions)
    : m_engine(engine)
    , m_name(name)
    , m_screen(screen)
    , m_config(config)
    , m_revisions(revisions)
    , m_file(BarContent::layoutFile(config))
    , m_animator(this)
{
    Qt::WindowFlags flags = Qt::Tool | Qt::FramelessWindowHint;
    flags.setFlag(Qt::WindowStaysOnTopHint, config.alwaysOnTop);
    setFlags(flags);
    setTitle(u"YasbBar"_s);
    setScreen(screen);
    setColor(Qt::transparent);
    connect(this, &QWindow::widthChanged, this, &BarWindow::fitItem);
    connect(this, &QWindow::heightChanged, this, &BarWindow::fitItem);
    if (QStringList errors; !loadContent(errors))
        qCritical().noquote() << u"Bar %1: %2"_s.arg(name, errors.join(u'\n'));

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
    if (config.autoHide == BarConfig::AutoHide::Always)
        setAutoHide(true);
    maximizedChanged();
    connect(screen, &QScreen::geometryChanged, this, &BarWindow::screenChanged, Qt::QueuedConnection);
    m_animator.show(true);
}

BarWindow::~BarWindow()
{
    AppBars::instance()->remove(this);
    MaximizedWindows::instance()->unfollow(this);
    m_animator.stop();
    m_autoHide.reset();
    removeAppBar();
    delete m_backdrop;
    m_backdrop = nullptr;
    // Windows also destroys the popup windows owned by this window, so Qt has to delete them first
    qDeleteAll(findChildren<BarContent *>(Qt::FindDirectChildrenOnly));
    m_content.reset();
}

void BarWindow::showContent(std::unique_ptr<BarContent> content)
{
    m_content.swap(content);
    m_content->item()->setParentItem(contentItem());
    if (m_config.length.unit == BarLength::Unit::Auto)
        connect(m_content.get(), &BarContent::lengthChanged, this, &BarWindow::fitItem);
    connect(m_content.get(), &BarContent::edgeRadiusChanged, this, &BarWindow::reposition);
    connect(m_content.get(), &BarContent::backdropChanged, this, &BarWindow::fitBackdrop);
    if (content) {
        disconnect(content.get(), nullptr, this, nullptr);
        content->item()->setParentItem(nullptr);
        content->setParent(this);
        content.release()->deleteLater();
    }
    QTimer::singleShot(0, m_engine, &QQmlEngine::trimComponentCache);
    warnAboutMissingSlots();
    followMaximized();
}

bool BarWindow::loadContent(QStringList &errors)
{
    const QString builtin = BarContent::builtinLayout();
    std::unique_ptr<BarContent> content = BarContent::load(this, m_file, errors);
    if (!content && !showsItsFile() && m_file != builtin) {
        if (!m_content) {
            const QString details = errors.join(u'\n');
            qCritical().noquote() << u"Bar %1 could not load %2, using the built-in bar:\n%3"_s.arg(m_name, m_file,
                                                                                                    details);
            showAlert(u"Failed to load the layout of bar '%1'"_s.arg(m_name),
                      u"YASB is showing its built-in bar instead."_s, details);
        }
        QStringList builtinErrors;
        content = BarContent::load(this, builtin, builtinErrors);
        errors += builtinErrors;
    }
    if (!content)
        return false;
    showContent(std::move(content));
    return true;
}

bool BarWindow::rebuild()
{
    if (QStringList errors; !loadContent(errors)) {
        const QString details = errors.join(u'\n');
        qCritical().noquote() << u"Bar %1 kept its current content, %2 could not be loaded:\n%3"_s.arg(m_name, m_file,
                                                                                                       details);
        showAlert(u"Failed to reload the layout of bar '%1'"_s.arg(m_name),
                  u"The bar keeps the version it shows now."_s, details);
        return false;
    }
    reposition();
    qInfo().noquote() << u"Bar %1 reloaded %2"_s.arg(m_name, QDir::toNativeSeparators(m_content->layout()));
    return true;
}

bool BarWindow::reload(const QSet<QString> &changed)
{
    if (m_content && !changed.contains(paths::key(m_file)) && !m_content->usesWidget(changed)
        && !m_content->widgetFilesChanged()) {
        m_content->loadTheme();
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
           || (m_content && (m_content->usesTheme(keys) || m_content->usesWidget(keys)));
}

bool BarWindow::widgetFilesChanged() const
{
    return m_content && m_content->widgetFilesChanged();
}

void BarWindow::warnAboutMissingSlots() const
{
    const QStringList slotNames = m_content->slotNames();
    for (const auto &[slot, names] : m_config.widgets) {
        if (!names.isEmpty() && !slotNames.contains(slot))
            qWarning().noquote() << u"Bar %1 has no slot '%2' in %3, so its widgets are not shown: %4"_s.arg(
                m_name, slot, QDir::toNativeSeparators(m_content->layout()), names.join(u", "_s));
    }
}

bool BarWindow::fitsContent() const
{
    // Island bars always use the full length of the screen edge, so auto is ignored
    return m_config.length.unit == BarLength::Unit::Auto && (!m_content || !m_content->edgeRadius());
}

int BarWindow::edgeOverhang(const QRect &bar, const QRect &screen) const
{
    // The curves at the ends of an island must not reserve screen space if the bar has an automatic length
    if (fitsContent() || !m_content)
        return 0;
    const bool spans = m_config.vertical() ? bar.top() == screen.top() && bar.height() == screen.height()
                                           : bar.left() == screen.left() && bar.width() == screen.width();
    return spans ? qCeil(m_content->edgeRadius().value_or(0)) : 0;
}

void BarWindow::reposition()
{
    const QRect screen = m_screen->geometry();
    // A bar with automatic length is animated inside a window with the full length of the screen edge. The window must
    // not be resized or moved while the bar slides or its content changes.
    const int length = m_config.length.unit == BarLength::Unit::Auto
                           ? (m_config.vertical() ? screen.height() : screen.width())
                           : (m_content ? m_content->length() : 0);
    const QRect bar = barGeometry(m_config, screen, barLength(m_config, screen, length));
    m_overhang = edgeOverhang(bar, screen);
    setGeometry(withCurves(bar, m_config.edge, m_overhang));
    fitItem();
    updateMask();
}

void BarWindow::fitItem()
{
    if (!m_content)
        return;
    QQuickItem *const item = m_content->item();
    const bool vertical = m_config.vertical();
    const int available = vertical ? height() : width();
    int length = available, offset = 0;
    if (fitsContent()) {
        length = std::max(0, std::min(m_content->length(), available));
        if (m_config.align == BarConfig::Align::Center)
            offset = (available - length) / 2;
        else if (m_config.align == BarConfig::Align::End)
            offset = available - length;
    }
    if (vertical) {
        item->setPosition(QPointF(m_config.edge == Qt::RightEdge ? m_overhang : 0, offset));
        item->setSize(QSizeF(std::max(0, width() - m_overhang), length));
    } else {
        item->setPosition(QPointF(offset, m_config.edge == Qt::BottomEdge ? m_overhang : 0));
        item->setSize(QSizeF(length, std::max(0, height() - m_overhang)));
    }
    fitBackdrop();
    if (m_overhang > 0)
        updateMask();
}

void BarWindow::fitBackdrop()
{
    if (m_backdrop == nullptr || !m_content)
        return;
    const auto shapes = m_content->backdropShapes();
    if (!shapes)
        qWarning().noquote() << u"Bar %1 has invalid backdropShapes, so it has no blur"_s.arg(m_name);
    const QQuickItem *const item = m_content->item();
    m_backdrop->setShapes(QRectF(item->position(), item->size()), shapes.value_or(QList<win::BackdropShape>()),
                          m_content->backdropPath());
}

void BarWindow::updateMask()
{
    // Transparent pixels of this window still receive clicks, so leave out the area that only exists for the curves
    const QRegion region = m_overhang > 0 ? clickableRegion(size(), m_config.edge, m_overhang) : QRegion();
    if (region != mask())
        setMask(region);
}

void BarWindow::screenChanged()
{
    reposition();
    if (hasAppBar())
        updateAppBar();
    if (m_autoHide)
        m_autoHide->placeZone();
    maximizedChanged();
}

void BarWindow::followMaximized()
{
    const bool wanted = (m_config.autoHide == BarConfig::AutoHide::Maximized && !m_config.reserveSpace)
                        || m_content->readsMaximizedWindow();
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
    if (m_content)
        m_content->setHasMaximizedWindow(maximized);
    if (maximized == m_hasMaximized)
        return;
    m_hasMaximized = maximized;
    if (m_config.autoHide != BarConfig::AutoHide::Maximized || m_config.reserveSpace)
        return;
    if (maximized) {
        m_hadAutoHide = m_autoHide != nullptr;
        setAutoHide(true);
    } else if (!m_hadAutoHide) {
        setAutoHide(false);
    }
}

void BarWindow::setAutoHide(bool enabled)
{
    if (enabled == (m_autoHide != nullptr))
        return;
    if (enabled) {
        removeAppBar();
        m_autoHide = std::make_unique<AutoHide>(this);
    } else {
        m_autoHide.reset();
        updateAppBar();
        if (!m_animator.isShown())
            showBar();
    }
    if (m_content)
        emit m_content->context()->autoHideChanged();
}

void BarWindow::updateAppBar()
{
    const BarMargin &margin = m_config.margin;
    const int across = m_config.vertical() ? margin.left + margin.right : margin.top + margin.bottom;
    m_appBar.add(m_handle, m_config.edge, m_config.thickness + across, m_screen, m_config.reserveSpace,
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
    m_animator.show();
}

void BarWindow::hideBar()
{
    m_animator.hide();
}

void BarWindow::runAction(BarAction action)
{
    const bool managesSpace = m_config.reserveSpace && m_autoHide == nullptr;
    if (action == BarAction::Show || (action == BarAction::Toggle && !m_animator.isShown())) {
        showBar();
        if (managesSpace && !hasAppBar())
            updateAppBar();
    } else {
        if (managesSpace)
            removeAppBar();
        hideBar();
    }
}

void BarWindow::mousePressEvent(QMouseEvent *event)
{
    emit pressed(event->position());
    QQuickWindow::mousePressEvent(event);
}
