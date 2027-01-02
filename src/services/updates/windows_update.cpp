#include "services/updates/windows_update.h"

#include "core/background.h"

#include <comdef.h>
#include <winrt/base.h>

#include <wuapi.h>

namespace {

// Reads a property of a COM object with the given getter
template<typename Object, typename Value>
Value read(Object *object, HRESULT (STDMETHODCALLTYPE Object::*get)(Value *))
{
    Value value{};
    winrt::check_hresult((object->*get)(&value));
    return value;
}

template<typename Object>
QString readText(Object *object, HRESULT (STDMETHODCALLTYPE Object::*get)(BSTR *))
{
    _bstr_t text;
    winrt::check_hresult((object->*get)(text.GetAddress()));
    return QString::fromWCharArray(text, text.length());
}

template<typename Item, typename List>
winrt::com_ptr<Item> itemAt(List *list, LONG index)
{
    winrt::com_ptr<Item> item;
    winrt::check_hresult(list->get_Item(index, item.put()));
    return item;
}

updates::Update describe(IUpdate *update)
{
    winrt::com_ptr<IUpdateIdentity> identity;
    winrt::check_hresult(update->get_Identity(identity.put()));
    winrt::com_ptr<IStringCollection> articles;
    winrt::check_hresult(update->get_KBArticleIDs(articles.put()));
    QStringList numbers;
    const LONG articleCount = read(articles.get(), &IStringCollection::get_Count);
    for (LONG index = 0; index < articleCount; ++index) {
        _bstr_t number;
        winrt::check_hresult(articles->get_Item(index, number.GetAddress()));
        numbers.append(u"KB"_s + QString::fromWCharArray(number, number.length()));
    }
    // For example Security Updates or Drivers. Other category types are names of products.
    winrt::com_ptr<ICategoryCollection> categories;
    winrt::check_hresult(update->get_Categories(categories.put()));
    QString category;
    const LONG categoryCount = read(categories.get(), &ICategoryCollection::get_Count);
    for (LONG index = 0; index < categoryCount && category.isEmpty(); ++index) {
        const auto one = itemAt<ICategory>(categories.get(), index);
        if (readText(one.get(), &ICategory::get_Type) == "UpdateClassification"_L1)
            category = readText(one.get(), &ICategory::get_Name);
    }
    return {.id = readText(identity.get(), &IUpdateIdentity::get_UpdateID),
            .name = readText(update, &IUpdate::get_Title),
            .details = {{u"category"_s, category},
                        {u"kb"_s, numbers.join(u", "_s)},
                        {u"severity"_s, readText(update, &IUpdate::get_MsrcSeverity)},
                        {u"downloaded"_s, read(update, &IUpdate::get_IsDownloaded) != VARIANT_FALSE}}};
}

} // namespace

updates::Found windowsupdate::check()
{
    const auto session = winrt::create_instance<IUpdateSession>(CLSID_UpdateSession);
    winrt::com_ptr<IUpdateSearcher> searcher;
    winrt::check_hresult(session->CreateUpdateSearcher(searcher.put()));
    winrt::com_ptr<ISearchResult> result;
    // Exclude updates that the user has hidden in Windows
    const winrt::hstring wanted = L"IsInstalled=0 and IsHidden=0";
    const BSTR criteria = SysAllocString(wanted.c_str());
    const HRESULT searched = searcher->Search(criteria, result.put());
    SysFreeString(criteria);
    // These errors come from Windows Update or the network. For all others, the service may be disabled.
    const int facility = HRESULT_FACILITY(searched);
    if (FAILED(searched) && (facility == FACILITY_WINDOWSUPDATE || facility == FACILITY_HTTP)) {
        qInfo() << "Windows Update could not search:" << Qt::hex << quint32(searched);
        throw background::Failure{u"Could not reach Windows Update. Check the internet connection."_s};
    }
    winrt::check_hresult(searched);
    winrt::com_ptr<IUpdateCollection> found;
    winrt::check_hresult(result->get_Updates(found.put()));
    updates::Found all;
    const LONG count = read(found.get(), &IUpdateCollection::get_Count);
    for (LONG index = 0; index < count; ++index)
        all.updates.append(describe(itemAt<IUpdate>(found.get(), index).get()));
    const auto system = winrt::create_instance<ISystemInformation>(CLSID_SystemInformation);
    all.restartRequired = read(system.get(), &ISystemInformation::get_RebootRequired) != VARIANT_FALSE;
    return all;
}
