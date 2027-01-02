#pragma once

#include <QHashFunctions>
#include <QString>

#include <optional>

// Identifies an icon
struct IconSource
{
    enum Kind {
        // A window handle
        Window,
        // A process ID
        Process,
        // An App User Model ID
        App,
        // A file, folder, shortcut or shell name such as shell:::{CLSID}
        File,
        // A SHSTOCKICONID, for example 31 for the empty and 32 for the full Recycle Bin
        Stock,
    };

    Kind kind = File;
    // Used for windows, processes and stock icons
    quint64 number = 0;
    // Used for apps and files
    QString text;

    static IconSource window(quint64 handle) { return {Window, handle, {}}; }
    static IconSource process(quint64 id) { return {Process, id, {}}; }
    static IconSource app(const QString &id) { return {App, 0, id}; }
    static IconSource file(const QString &path) { return {File, 0, path}; }

    // The URL for an Image in QML. A new revision makes QML request the icon again after IconService has loaded it.
    QString url(int revision) const;
    // Parses the part of the URL after image://icon/
    static std::optional<IconSource> fromUrl(const QString &id);

    bool isEmpty() const { return kind == App || kind == File ? text.isEmpty() : kind != Stock && number == 0; }
    bool operator==(const IconSource &) const = default;
    friend size_t qHash(const IconSource &source, size_t seed = 0)
    {
        return qHashMulti(seed, int(source.kind), source.number, source.text);
    }
};
