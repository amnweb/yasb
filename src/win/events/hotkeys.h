#pragma once

#include "win/windows.h"

#include <QList>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

namespace win {

class NativeWindow;

struct KeyCombination
{
    UINT modifiers = 0;
    UINT key = 0;

    bool operator==(const KeyCombination &) const = default;
};

// Parses a hotkey such as win+c or ctrl+shift+f1. Returns nothing if the text is empty or invalid. Errors are logged.
std::optional<KeyCombination> parseHotkey(const QString &text);

// Global hotkeys. They are registered as long as this object exists.
class Hotkeys
{
public:
    explicit Hotkeys(std::function<void(const KeyCombination &)> pressed);
    ~Hotkeys();

    // Replaces all registered hotkeys
    void set(const QList<KeyCombination> &combinations, const QStringList &names);
    void clear();

private:
    std::function<void(const KeyCombination &)> m_pressed;
    std::unique_ptr<NativeWindow> m_window;
    // The index is the ID of the hotkey. Empty if Windows has rejected it.
    QList<std::optional<KeyCombination>> m_registered;
};

} // namespace win
