#include "bar/bar_content.h"

#include "app/alerts.h"
#include "bar/bar_window.h"
#include "config/widget_files.h"
#include "core/paths.h"

#include <QDir>
#include <QFileInfo>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>

namespace {

bool isDefault(const QString &name)
{
    return name.isEmpty() || name.compare(u"default"_s, Qt::CaseInsensitive) == 0;
}

// Finds a layout or theme file from config.yaml, ignoring case. name can be a .qml path relative to the config folder,
// an addon such as amnweb.nord, which is nord.qml in folder/amnweb.nord, or the name of a .qml file in folder. If the
// file doesn't exist, the expected path is returned.
QString configFile(const QString &name, const QString &folder)
{
    QString path;
    if (name.endsWith(u".qml"_s, Qt::CaseInsensitive))
        path = QDir::cleanPath(QDir(paths::configDir()).absoluteFilePath(QDir::fromNativeSeparators(name)));
    else if (name.contains(u'.'))
        path = folder + u'/' + name + u'/' + widgets::fileName(name);
    else
        path = folder + u'/' + name + u".qml"_s;
    return QFileInfo(path).isFile() ? paths::onDisk(path) : path;
}

QStringList errorsOf(const QQmlComponent &component)
{
    QStringList errors;
    for (const QQmlError &error : component.errors())
        errors.append(error.toString());
    return errors;
}

// Returns null and the error if this isn't a theme
QObject *createTheme(QQmlEngine *engine, const QUrl &url, QString &error)
{
    QQmlComponent component(engine, url);
    std::unique_ptr<QObject> theme(component.isError() ? nullptr : component.create());
    if (theme && theme->property("colors").isValid())
        return theme.release();
    const QStringList errors = errorsOf(component);
    error = errors.isEmpty()
                ? u"%1 is not a theme, its root must be Theme from 'import Yasb.Themes'"_s.arg(url.toLocalFile())
                : errors.join(u"; "_s);
    return nullptr;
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

QString BarContent::builtinLayout()
{
    return paths::qmlDir() + u"/Yasb/Bar/Bar.qml"_s;
}

QString BarContent::layoutFile(const BarConfig &config)
{
    return isDefault(config.layout) ? builtinLayout() : configFile(config.layout, paths::layoutsDir());
}

QString BarContent::themeFile(const BarConfig &config)
{
    return isDefault(config.theme) ? QString() : configFile(config.theme, paths::themesDir());
}

std::unique_ptr<BarContent> BarContent::load(BarWindow *bar, const QString &layout, QStringList &errors)
{
    if (!QFileInfo(layout).isFile()) {
        errors = {u"%1 does not exist"_s.arg(QDir::toNativeSeparators(layout))};
        return nullptr;
    }
    std::unique_ptr<BarContent> content(new BarContent(bar, layout));
    errors = content->loadLayout();
    if (!errors.isEmpty())
        return nullptr;
    return content;
}

BarContent::BarContent(BarWindow *bar, const QString &layout)
    : m_bar(bar)
    , m_layout(layout)
    , m_context(bar)
{
    QVariantMap slotWidgets;
    const auto files = widgets::ofBar(bar->config());
    for (auto slot = files.cbegin(); slot != files.cend(); ++slot) {
        QVariantList entries;
        for (const WidgetFile &file : slot.value()) {
            m_widgetKeys.insert(paths::key(file.path));
            entries.append(QVariantMap{{u"name"_s, file.name}, {u"url"_s, bar->revisions().url(file.path).toString()}});
        }
        slotWidgets.insert(slot.key(), entries);
    }
    m_context.setWidgets(slotWidgets);
    loadTheme();
}

BarContent::~BarContent()
{
    if (m_item)
        m_item->setParentItem(nullptr);
}

QStringList BarContent::loadLayout()
{
    QQmlComponent component(m_bar->engine(), m_bar->revisions().url(m_layout));
    std::unique_ptr<QObject> root;
    if (!component.isError())
        root.reset(component.createWithInitialProperties({{u"context"_s, QVariant::fromValue<QObject *>(&m_context)}}));
    if (const QStringList errors = errorsOf(component); !errors.isEmpty())
        return errors;
    auto *item = qobject_cast<QQuickItem *>(root.get());
    if (item == nullptr || !item->property("slotNames").isValid())
        return {u"%1 is not a bar, its root must be Bar or BarBase from 'import Yasb.Bar'"_s.arg(
            QDir::toNativeSeparators(m_layout))};
    root.release();
    m_item.reset(item);
    connect(item, m_bar->config().vertical() ? &QQuickItem::implicitHeightChanged : &QQuickItem::implicitWidthChanged,
            this, &BarContent::lengthChanged);
    if (edgeRadius())
        connect(item, SIGNAL(edgeRadiusChanged()), this, SIGNAL(edgeRadiusChanged()));
    connect(item, SIGNAL(backdropShapesChanged()), this, SIGNAL(backdropChanged()));
    connect(item, SIGNAL(backdropPathChanged()), this, SIGNAL(backdropChanged()));
    return {};
}

void BarContent::loadTheme()
{
    QQmlEngine *const engine = m_bar->engine();
    const QString file = themeFile(m_bar->config());
    QObject *theme = nullptr;
    QString error;
    m_themeKey.clear();
    if (QFileInfo(file).isFile()) {
        m_themeKey = paths::key(file);
        theme = createTheme(engine, m_bar->revisions().url(file), error);
    } else if (!file.isEmpty()) {
        error = u"Theme '%1' not found: name a .qml file in %2, or a path to one"_s.arg(
            m_bar->config().theme, QDir::toNativeSeparators(paths::themesDir()));
    }
    if (!error.isEmpty()) {
        qCritical().noquote() << u"Bar %1 uses the default theme, its theme could not load: %2"_s.arg(m_bar->name(),
                                                                                                      error);
        showAlert(u"Failed to load the theme of bar '%1'"_s.arg(m_bar->name()),
                  u"The bar uses the default theme instead."_s, error);
    }
    if (theme == nullptr) {
        theme = createTheme(engine, paths::url(paths::qmlDir() + u"/Yasb/Themes/Theme.qml"_s), error);
        if (theme == nullptr)
            qCritical().noquote() << "YASB's own theme could not load:" << error;
    }
    m_context.setTheme(theme);
    m_theme.reset(theme);
}

bool BarContent::widgetFilesChanged() const
{
    QSet<QString> current;
    for (const QList<WidgetFile> &files : widgets::ofBar(m_bar->config())) {
        for (const WidgetFile &file : files)
            current.insert(paths::key(file.path));
    }
    return current != m_widgetKeys;
}

QStringList BarContent::slotNames() const
{
    return m_item->property("slotNames").toStringList();
}

int BarContent::length() const
{
    return qCeil(m_bar->config().vertical() ? m_item->implicitHeight() : m_item->implicitWidth());
}

std::optional<qreal> BarContent::edgeRadius() const
{
    const QVariant radius = m_item->property("edgeRadius");
    return radius.isValid() ? std::optional(radius.toReal()) : std::nullopt;
}

std::optional<QList<win::BackdropShape>> BarContent::backdropShapes() const
{
    QVariant value = m_item->property("backdropShapes");
    if (value.canConvert<QJSValue>())
        value = value.value<QJSValue>().toVariant();
    if (value.typeId() != QMetaType::QVariantList)
        return std::nullopt;
    QList<win::BackdropShape> shapes;
    for (const QVariant &entry : value.toList()) {
        const QVariantMap map = entry.toMap();
        bool valid = true;
        const auto number = [&](const QString &name) {
            bool isNumber = false;
            const qreal result = map.value(name).toReal(&isNumber);
            valid = valid && isNumber;
            return result;
        };
        const QPointF position(number(u"x"_s), number(u"y"_s));
        const QSizeF size(number(u"width"_s), number(u"height"_s));
        const qreal radius = number(u"radius"_s);
        if (!valid)
            return std::nullopt;
        shapes.append({QRectF(position, size), radius});
    }
    return shapes;
}

QString BarContent::backdropPath() const
{
    return m_item->property("backdropPath").toString();
}

bool BarContent::readsMaximizedWindow() const
{
    return isRead(m_item.get(), SIGNAL(hasMaximizedWindowChanged()));
}

void BarContent::setHasMaximizedWindow(bool maximized)
{
    if (m_item->property("hasMaximizedWindow").toBool() != maximized)
        m_item->setProperty("hasMaximizedWindow", maximized);
}
