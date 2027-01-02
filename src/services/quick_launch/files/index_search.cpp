#include "services/quick_launch/files/index_search.h"

#include <QRegularExpression>

#include <winrt/base.h>

// Required by adoint.h
#include <objbase.h>

#include <adoint.h>
#include <oleauto.h>

// Windows Search is queried with SQL through ADO, see
// https://learn.microsoft.com/windows/win32/search/-search-sql-windowssearch-entry
namespace {

struct Variant : VARIANT
{
    Variant() { VariantInit(this); }
    ~Variant() { VariantClear(this); }
    Q_DISABLE_COPY_MOVE(Variant)
};

winrt::com_ptr<_ADOConnection> connectToIndex()
{
    CLSID id;
    winrt::check_hresult(CLSIDFromProgID(L"ADODB.Connection", &id));
    const auto connection = winrt::create_instance<_ADOConnection>(id);
    const winrt::hstring source = L"Provider=Search.CollatorDSO;Extended Properties='Application=Windows';";
    const std::unique_ptr<wchar_t, decltype(&SysFreeString)> text(SysAllocString(source.c_str()), SysFreeString);
    winrt::check_hresult(connection->Open(text.get(), nullptr, nullptr, adOptionUnspecified));
    return connection;
}

// Returns a field of a row. The first dimension of the array contains the fields.
const VARIANT &field(const VARIANT &rows, LONG column, LONG row)
{
    LONG place[]{column, row};
    void *value = nullptr;
    winrt::check_hresult(SafeArrayPtrOfIndex(rows.parray, place, &value));
    return *static_cast<const VARIANT *>(value);
}

QString textOf(const VARIANT &value)
{
    return value.vt == VT_BSTR ? QString::fromWCharArray(value.bstrVal, SysStringLen(value.bstrVal)) : QString();
}

qint64 numberOf(const VARIANT &value)
{
    Variant number;
    return SUCCEEDED(VariantChangeType(&number, &value, 0, VT_I8)) ? number.llVal : 0;
}

} // namespace

bool hasFileIndex()
{
    try {
        connectToIndex()->Close();
        return true;
    } catch (const winrt::hresult_error &) {
        return false;
    }
}

QList<FoundFile> searchIndex(const QString &query, int most)
{
    // Parameters are not supported, so remove all characters that could end the quoted text
    static const QRegularExpression unsafe(uR"([^\w\s.\-()*?])"_s, QRegularExpression::UseUnicodePropertiesOption);
    QString pattern = QString(query).remove(unsafe).trimmed();
    if (pattern.isEmpty())
        return {};
    const bool hasWildcards = pattern.contains(u'*') || pattern.contains(u'?');
    pattern.replace(u"_"_s, u"[_]"_s).replace(u'*', u'%').replace(u'?', u'_');
    if (!hasWildcards)
        pattern = u'%' + pattern + u'%';
    const QString sql = u"SELECT TOP %1 System.ItemPathDisplay, System.ItemType, System.Size FROM SystemIndex "
                        "WHERE System.FileName LIKE '%2' AND SCOPE='file:' ORDER BY System.Search.Rank DESC"_s.arg(
                            QString::number(most), pattern);
    const auto connection = connectToIndex();
    const std::unique_ptr<wchar_t, decltype(&SysFreeString)> text(
        SysAllocString(reinterpret_cast<const wchar_t *>(sql.utf16())), SysFreeString);
    winrt::com_ptr<_ADORecordset> records;
    Variant affected;
    winrt::check_hresult(connection->Execute(text.get(), &affected, adCmdText, records.put()));
    VARIANT_BOOL isEnd = VARIANT_TRUE;
    winrt::check_hresult(records->get_EOF(&isEnd));
    QList<FoundFile> found;
    if (isEnd == VARIANT_FALSE) {
        Variant missing, rows;
        missing.vt = VT_ERROR;
        missing.scode = DISP_E_PARAMNOTFOUND;
        winrt::check_hresult(records->GetRows(adGetRowsRest, missing, missing, &rows));
        LONG last = -1;
        winrt::check_hresult(SafeArrayGetUBound(rows.parray, 2, &last));
        for (LONG row = 0; row <= last; ++row) {
            if (const QString path = textOf(field(rows, 0, row)); !path.isEmpty())
                found.append({path, textOf(field(rows, 1, row)) == u"Directory", numberOf(field(rows, 2, row))});
        }
    }
    records->Close();
    connection->Close();
    return found;
}
