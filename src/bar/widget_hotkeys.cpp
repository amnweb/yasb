#include "bar/widget_hotkeys.h"

#include "bar/bar_window.h"
#include "qml_types/hotkey.h"
#include "win/window/desktop.h"

namespace {

// Collects the widgets loaded by the slots of the bar. This uses childItems() instead of findChildren(), because
// Repeater delegates are only visual children.
void collectWidgets(const QQuickItem *root, QList<QObject *> &widgets)
{
    for (const QQuickItem *child : root->childItems()) {
        QVariant model = child->property("modelData");
        if (model.canConvert<QJSValue>())
            model = model.value<QJSValue>().toVariant();
        auto *widget = child->property("item").value<QObject *>();
        if (widget != nullptr && model.typeId() == QMetaType::QVariantMap)
            widgets.append(widget);
        else
            collectWidgets(child, widgets);
    }
}

QList<Hotkey *> hotkeysOf(const BarWindow *bar)
{
    QList<Hotkey *> hotkeys;
    if (bar->item() == nullptr)
        return hotkeys;
    QList<QObject *> widgets;
    collectWidgets(bar->item(), widgets);
    for (const QObject *widget : std::as_const(widgets))
        hotkeys += widget->findChildren<Hotkey *>();
    return hotkeys;
}

} // namespace

WidgetHotkeys::WidgetHotkeys()
    : m_hotkeys([this](const win::KeyCombination &pressed) { press(pressed); })
{
}

void WidgetHotkeys::set(const QList<BarWindow *> &bars)
{
    clear();
    m_bars = bars;
    QList<win::KeyCombination> combinations;
    QStringList names;
    for (const BarWindow *bar : bars) {
        for (const Hotkey *hotkey : hotkeysOf(bar)) {
            const auto keys = win::parseHotkey(hotkey->keys());
            if (!keys || combinations.contains(*keys))
                continue;
            combinations.append(*keys);
            names.append(hotkey->keys());
            m_bindings.append({*keys, hotkey->screen()});
        }
    }
    m_hotkeys.set(combinations, names);
}

void WidgetHotkeys::clear()
{
    m_hotkeys.clear();
    m_bindings.clear();
    m_bars.clear();
}

void WidgetHotkeys::press(const win::KeyCombination &pressed)
{
    const auto binding = std::ranges::find(m_bindings, pressed, &Binding::keys);
    if (binding == m_bindings.end())
        return;
    const QScreen *screen = win::targetScreen(binding->screen);
    if (screen == nullptr)
        return;
    auto found = std::ranges::find(m_bars, screen, &BarWindow::targetScreen);
    if (found == m_bars.end())
        found = std::ranges::find(m_bars, QGuiApplication::primaryScreen(), &BarWindow::targetScreen);
    const QScreen *barScreen = (found != m_bars.end() ? *found : m_bars.first())->targetScreen();
    const QString screenName = screen->name();
    QList<QPointer<Hotkey>> matching;
    for (const BarWindow *bar : std::as_const(m_bars)) {
        if (bar->targetScreen() != barScreen)
            continue;
        for (Hotkey *hotkey : hotkeysOf(bar)) {
            if (win::parseHotkey(hotkey->keys()) == pressed)
                matching.append(hotkey);
        }
    }
    for (const QPointer<Hotkey> &hotkey : std::as_const(matching)) {
        if (hotkey)
            emit hotkey->activated(screenName);
    }
}
