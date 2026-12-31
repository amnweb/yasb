#include "icons/extract.h"

#include <QFile>
#include <QList>

#include <shellapi.h>
#include <shlobj_core.h>
#include <winrt/base.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

namespace {

constexpr UINT WINDOW_TIMEOUT = 200;

QImage toImage(HICON icon)
{
    ICONINFO info;
    if (icon == nullptr || !GetIconInfo(icon, &info))
        return {};
    const bool hasColors = info.hbmColor != nullptr;
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    // Skip icons that only have two colors
    return hasColors ? QImage::fromHICON(icon) : QImage();
}

QImage takeImage(HICON icon)
{
    const QImage image = toImage(icon);
    if (icon != nullptr)
        DestroyIcon(icon);
    return image;
}

// Converts a bitmap from the shell. QImage::fromHBITMAP would lose the alpha channel, and some of these bitmaps are
// upside down.
QImage takeImage(HBITMAP bitmap)
{
    BITMAP size{};
    QImage image;
    if (GetObjectW(bitmap, sizeof size, &size) != 0) {
        image = QImage(size.bmWidth, std::abs(size.bmHeight), QImage::Format_ARGB32);
        BITMAPINFO info{.bmiHeader{.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = image.width(),
                                   .biHeight = -image.height(),
                                   .biPlanes = 1,
                                   .biBitCount = 32}};
        const HDC screen = GetDC(nullptr);
        if (GetDIBits(screen, bitmap, 0, UINT(image.height()), image.bits(), &info, DIB_RGB_COLORS) == 0)
            image = {};
        ReleaseDC(nullptr, screen);
    }
    DeleteObject(bitmap);
    return image;
}

// Finds the best size in the directory of an icon, or returns 0. The number of entries is at offset 4, and the entries
// start at offset 6.
int storedSize(QByteArrayView directory, qsizetype entrySize, int wanted)
{
    if (directory.size() < 6)
        return 0;
    const qsizetype count = std::min<qsizetype>(quint8(directory[4]) | quint8(directory[5]) << 8,
                                                (directory.size() - 6) / entrySize);
    int best = 0;
    for (qsizetype index = 0; index < count; ++index) {
        const int stored = quint8(directory[6 + index * entrySize]);
        // The size is stored in one byte, so 0 means 256
        const int size = stored == 0 ? 256 : stored;
        if (best == 0 || (best < wanted ? size > best : size >= wanted && size < best))
            best = size;
    }
    return best;
}

struct FreeFile
{
    using pointer = HMODULE;
    void operator()(HMODULE module) const { FreeLibrary(module); }
};

double lanczos(double x)
{
    constexpr double LOBES = 3;
    if (x == 0)
        return 1;
    if (std::abs(x) >= LOBES)
        return 0;
    const double angle = std::numbers::pi * x;
    return LOBES * std::sin(angle) * std::sin(angle / LOBES) / (angle * angle);
}

// Scales the rows with a Lanczos filter and returns the image transposed. Calling it twice scales both directions.
QImage scaledRowsTurned(const QImage &image, int width)
{
    const double ratio = double(image.width()) / width, spread = std::max(1.0, ratio);
    QImage turned(image.height(), width, QImage::Format_ARGB32_Premultiplied);
    for (int x = 0; x < width; ++x) {
        const double center = (x + 0.5) * ratio;
        const int first = std::max(0, int(center - 3 * spread + 0.5));
        const int last = std::min(image.width(), int(center + 3 * spread + 0.5));
        QVarLengthArray<double, 64> weights;
        double total = 0;
        for (int source = first; source < last; ++source) {
            weights.append(lanczos((source + 0.5 - center) / spread));
            total += weights.last();
        }
        auto *line = reinterpret_cast<QRgb *>(turned.scanLine(x));
        for (int y = 0; y < image.height(); ++y) {
            const auto *row = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            double red = 0, green = 0, blue = 0, alpha = 0;
            for (int source = first; source < last; ++source) {
                const double weight = weights[source - first] / total;
                red += qRed(row[source]) * weight;
                green += qGreen(row[source]) * weight;
                blue += qBlue(row[source]) * weight;
                alpha += qAlpha(row[source]) * weight;
            }
            const int opacity = std::clamp(int(std::lround(alpha)), 0, 255);
            const auto channel = [opacity](double value) { return std::clamp(int(std::lround(value)), 0, opacity); };
            line[y] = qRgba(channel(red), channel(green), channel(blue), opacity);
        }
    }
    return turned;
}

} // namespace

QImage icons::fromResources(const QString &path, int index, int size)
{
    const std::unique_ptr<HMODULE, FreeFile> file(
        LoadLibraryExW(win::wide(path), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE));
    if (file == nullptr)
        return {};
    // Names can be numbers, or strings that are only valid during the callback
    std::wstring name;
    LPCWSTR id = MAKEINTRESOURCEW(-index);
    if (index >= 0) {
        struct Search
        {
            int left;
            std::wstring &name;
            LPCWSTR id = nullptr;
        } search{index, name};
        EnumResourceNamesW(
            file.get(), RT_GROUP_ICON,
            [](HMODULE, LPCWSTR, LPWSTR found, LONG_PTR data) -> BOOL {
                auto &search = *reinterpret_cast<Search *>(data);
                if (search.left-- > 0)
                    return TRUE;
                if (IS_INTRESOURCE(found)) {
                    search.id = found;
                } else {
                    search.name = found;
                    search.id = search.name.c_str();
                }
                return FALSE;
            },
            LONG_PTR(&search));
        id = search.id;
    }
    const HRSRC resource = id != nullptr ? FindResourceW(file.get(), id, RT_GROUP_ICON) : nullptr;
    const HGLOBAL group = resource != nullptr ? LoadResource(file.get(), resource) : nullptr;
    if (group == nullptr)
        return {};
    const int stored = storedSize(
        {static_cast<const char *>(LockResource(group)), SizeofResource(file.get(), resource)}, 14, size);
    // Don't use LR_SHARED. Windows caches shared icons by module handle, and the next file can get the same handle.
    return stored == 0 ? QImage()
                       : takeImage(static_cast<HICON>(LoadImageW(file.get(), id, IMAGE_ICON, stored, stored, 0)));
}

QImage icons::fromIconFile(const QString &path, int size)
{
    QFile file(path);
    const int stored = file.open(QIODevice::ReadOnly) ? storedSize(file.readAll(), 16, size) : 0;
    if (stored == 0)
        return {};
    return takeImage(
        static_cast<HICON>(LoadImageW(nullptr, win::wide(path), IMAGE_ICON, stored, stored, LR_LOADFROMFILE)));
}

QImage icons::fromShell(const QString &name, int size)
{
    winrt::com_ptr<IShellItemImageFactory> factory;
    HBITMAP bitmap = nullptr;
    if (FAILED(SHCreateItemFromParsingName(win::wide(name), nullptr, IID_PPV_ARGS(factory.put())))
        || FAILED(factory->GetImage({size, size}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bitmap)))
        return {};
    return takeImage(bitmap);
}

QImage icons::fromStock(int id)
{
    SHSTOCKICONINFO info{.cbSize = sizeof info};
    if (FAILED(SHGetStockIconInfo(SHSTOCKICONID(id), SHGSI_ICON | SHGSI_LARGEICON, &info)))
        return {};
    return takeImage(info.hIcon);
}

QImage icons::fromHandle(HICON icon)
{
    return toImage(icon);
}

std::optional<QImage> icons::fromWindow(HWND window)
{
    // Try the big icon first, because some programs use a document icon as their small one
    for (const WPARAM kind : {ICON_BIG, ICON_SMALL}) {
        DWORD_PTR icon = 0;
        // Without SMTO_BLOCK, the timeout starts again with every incoming message
        if (SendMessageTimeoutW(window, WM_GETICON, kind, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, WINDOW_TIMEOUT, &icon) == 0)
            return std::nullopt;
        // The icon is owned by the window, so it must not be destroyed here
        if (const QImage image = toImage(reinterpret_cast<HICON>(icon)); !drawnArea(image).isEmpty())
            return image;
    }
    return QImage();
}

QImage icons::fromWindowClass(HWND window)
{
    const QImage little = toImage(reinterpret_cast<HICON>(GetClassLongPtrW(window, GCLP_HICONSM)));
    const QImage big = toImage(reinterpret_cast<HICON>(GetClassLongPtrW(window, GCLP_HICON)));
    return big.width() > little.width() ? big : little;
}

QImage icons::defaultApp()
{
    const int size = GetSystemMetrics(SM_CXICON);
    return toImage(static_cast<HICON>(LoadImageW(nullptr, IDI_APPLICATION, IMAGE_ICON, size, size, LR_SHARED)));
}

QImage icons::scaled(const QImage &image, QSize size)
{
    const QImage source = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (source.size() == size || source.isNull() || size.isEmpty())
        return source;
    return scaledRowsTurned(scaledRowsTurned(source, size.width()), size.height());
}

QRect icons::drawnArea(const QImage &image)
{
    if (image.isNull())
        return {};
    const QImage pixels = image.convertToFormat(QImage::Format_ARGB32);
    int left = pixels.width(), top = pixels.height(), right = -1, bottom = -1;
    for (int y = 0; y < pixels.height(); ++y) {
        const auto *row = reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
        for (int x = 0; x < pixels.width(); ++x) {
            if (qAlpha(row[x]) == 0)
                continue;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = y;
        }
    }
    return right < 0 ? QRect() : QRect(QPoint(left, top), QPoint(right, bottom));
}
