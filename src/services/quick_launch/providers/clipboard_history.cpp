#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"
#include "win/shell/shell.h"
#include "win/text.h"

#include <QBuffer>
#include <QDateTime>
#include <QImage>
#include <QLocale>

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>

namespace {

using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace std::chrono_literals;

// The maximum length of a text in the preview
constexpr int LONGEST_TEXT = 1500;
constexpr QSize LARGEST_IMAGE{800, 600};

// Waits up to 5 seconds for the result
template<typename Operation>
auto finished(const Operation &operation)
{
    if (operation.wait_for(5s) == winrt::Windows::Foundation::AsyncStatus::Started) {
        operation.Cancel();
        throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    return operation.GetResults();
}

QByteArray readAll(const winrt::Windows::Storage::Streams::RandomAccessStreamReference &reference)
{
    const auto stream = finished(reference.OpenReadAsync());
    winrt::Windows::Storage::Streams::Buffer buffer(uint32_t(stream.Size()));
    const auto read = finished(
        stream.ReadAsync(buffer, buffer.Capacity(), winrt::Windows::Storage::Streams::InputStreamOptions::None));
    return {reinterpret_cast<const char *>(read.data()), qsizetype(read.Length())};
}

QString oneLine(const QString &text)
{
    const QString line = text.simplified();
    return line.size() > 90 ? line.first(89) + u"..."_s : line;
}

SearchResult hint(const QString &title, const QString &description, const QString &icon = u"clipboard"_s)
{
    return {.title = title, .description = description, .icon = quickLaunchIcon(icon)};
}

SearchResult textRow(const QString &text, bool isRich, const QString &details)
{
    const QString kind = isRich ? u"Rich Text"_s : u"Plain Text"_s, trimmed = text.trimmed();
    const qsizetype words = text.simplified().split(u' ', Qt::SkipEmptyParts).size();
    SearchResult result = hint(oneLine(text), u"%1 - %2 words"_s.arg(kind).arg(words), u"text"_s);
    result.preview = {
        .kind = Preview::Text,
        .text = trimmed.size() > LONGEST_TEXT ? trimmed.first(LONGEST_TEXT - 1) + u"..."_s : trimmed,
        .title =
            u"%1 - %2 words, %3 chars, %4 lines"_s.arg(kind).arg(words).arg(text.size()).arg(text.count(u'\n') + 1),
        .subtitle = details};
    return result;
}

SearchResult imageRow(const QByteArray &data, const QString &details)
{
    const QImage image = QImage::fromData(data);
    const QString size = image.isNull() ? u"Unknown"_s : u"%1x%2"_s.arg(image.width()).arg(image.height());
    const bool isLarge = image.width() > LARGEST_IMAGE.width() || image.height() > LARGEST_IMAGE.height();
    QBuffer png;
    (isLarge ? image.scaled(LARGEST_IMAGE, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image).save(&png, "PNG");
    SearchResult result = hint(u"Image - "_s + size, u"Bitmap - "_s + sizeText(data.size()), u"image"_s);
    result.preview = {.kind = Preview::Image,
                      .image = pngUrl(png.data()),
                      .title = u"Image - %1 - %2"_s.arg(size, sizeText(data.size())),
                      .subtitle = details + u"\nDimension: "_s + size};
    return result;
}

SearchResult rowOf(const ClipboardHistoryItem &item)
{
    const DataPackageView content = item.Content();
    QStringList formats;
    for (const winrt::hstring &format : content.AvailableFormats())
        formats.append(win::text(format));
    const auto time = std::chrono::floor<std::chrono::milliseconds>(winrt::clock::to_sys(item.Timestamp()));
    const QDateTime copied = QDateTime::fromMSecsSinceEpoch(time.time_since_epoch().count());
    const QString details = QLocale::system().toString(copied, QLocale::ShortFormat) + u"\nFormats: "_s
                            + formats.join(u", "_s);
    SearchResult result = hint(u"Clipboard item"_s, u"Unsupported format"_s);
    try {
        if (content.Contains(StandardDataFormats::Text()))
            result = textRow(win::text(finished(content.GetTextAsync())), content.Contains(StandardDataFormats::Html()),
                             details);
        else if (content.Contains(StandardDataFormats::Bitmap()))
            result = imageRow(readAll(finished(content.GetBitmapAsync())), details);
    } catch (const winrt::hresult_error &error) {
        qWarning().noquote() << "Could not read an item of the clipboard history -" << win::text(error.message());
    }
    result.description += u" · "_s + QLocale::system().toString(copied.time(), QLocale::ShortFormat);
    result.data[u"id"_s] = win::text(item.Id());
    result.actions = {{u"copy"_s, u"Copy to clipboard"_s},
                      {.id = u"delete"_s, .label = u"Delete from history"_s, .separatorBefore = true}};
    return result;
}

class ClipboardHistory : public Provider
{
public:
    using Provider::Provider;

    QList<SearchResult> search(const QString &text, const Cancelled &cancelled) override
    {
        SearchResult clear = hint(u"Clear clipboard history"_s, u"Delete all saved history items"_s, u"clear"_s);
        clear.data[u"clear"_s] = true;
        if (QStringList{u"clear"_s, u"clear all"_s, u"clear history"_s}.contains(text, Qt::CaseInsensitive))
            return {clear};
        if (!m_loaded) {
            const auto history = finished(Clipboard::GetHistoryItemsAsync());
            if (history.Status() != ClipboardHistoryItemsResultStatus::Success)
                return {problem(history.Status())};
            if (!load(history, cancelled))
                return {};
        }
        if (m_rows.isEmpty())
            return {hint(u"Clipboard history is empty"_s, u"Copy something to start"_s)};
        QList<SearchResult> results;
        for (const SearchResult &row : std::as_const(m_rows)) {
            if (row.title.contains(text, Qt::CaseInsensitive) || row.description.contains(text, Qt::CaseInsensitive))
                results.append(row);
        }
        if (results.isEmpty())
            return {hint(u"No clipboard matches"_s, u"Try a different search term"_s)};
        if (text.isEmpty()) {
            results = results.mid(0, maxResults() - 1);
            results.append(clear);
        }
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        if (result.data.contains(u"clear"_s)) {
            Clipboard::ClearHistory();
            m_loaded = false;
            return Refresh;
        }
        if (result.data.contains(u"settings"_s)) {
            win::shellOpen(u"ms-settings:clipboard"_s);
            return Close;
        }
        return runAction(u"copy"_s, result);
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        const auto item = m_items.find(result.data.value(u"id"_s).toString());
        if (item == m_items.end())
            return Stay;
        if (action == u"copy") {
            if (Clipboard::SetHistoryItemAsContent(item->second) != SetHistoryItemAsContentStatus::Success)
                qWarning() << "Could not copy an item of the clipboard history - it isn't there any more";
            return Close;
        }
        Clipboard::DeleteItemFromHistory(item->second);
        m_rows.removeIf([&](const SearchResult &row) { return row.data[u"id"_s] == item->first; });
        m_items.erase(item);
        return Refresh;
    }

    // Keep the results, because loading all images again takes a while
    void popupClosed() override { m_loaded = false; }

private:
    static SearchResult problem(ClipboardHistoryItemsResultStatus status)
    {
        if (status == ClipboardHistoryItemsResultStatus::ClipboardHistoryDisabled) {
            SearchResult result = hint(u"Clipboard history is disabled"_s,
                                       u"Open Settings > System > Clipboard to enable"_s, u"warning"_s);
            result.data[u"settings"_s] = true;
            return result;
        }
        return hint(u"Clipboard access denied"_s, u"Try again while YASB is focused"_s, u"warning"_s);
    }

    // Returns false if it was cancelled
    bool load(const ClipboardHistoryItemsResult &history, const Cancelled &cancelled)
    {
        QHash<QString, SearchResult> known;
        for (const SearchResult &row : std::as_const(m_rows))
            known.insert(row.data[u"id"_s].toString(), row);
        QList<SearchResult> rows;
        std::map<QString, ClipboardHistoryItem> items;
        for (const ClipboardHistoryItem &item : history.Items()) {
            if (cancelled)
                return false;
            if (rows.size() == std::max(option(u"max_items"_s, 30), 1))
                break;
            const QString id = win::text(item.Id());
            rows.append(known.contains(id) ? known[id] : rowOf(item));
            items.emplace(id, item);
        }
        m_rows = rows;
        m_items = std::move(items);
        m_loaded = true;
        return true;
    }

    QList<SearchResult> m_rows;
    // The key is the ID of the item
    std::map<QString, ClipboardHistoryItem> m_items;
    bool m_loaded = false;
};

} // namespace

Provider *makeClipboardHistory(const ProviderSettings &settings)
{
    return new ClipboardHistory(settings);
}
