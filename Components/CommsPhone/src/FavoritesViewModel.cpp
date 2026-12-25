/*++

Module Name:

    FavoritesViewModel.cpp

Abstract:

    Speed dial.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"

namespace CallsApp
{
static std::wstring
SpeedDialFile()
{
    return Std(Windows::Storage::ApplicationData::Current->LocalFolder->Path) + L"\\SpeedDial.json";
}

static std::vector<SpeedDial>
LoadSpeedDial()
{
    using namespace Windows::Data::Json;
    std::vector<SpeedDial> result;
    std::string bytes;
    auto file =
        CreateFile2(SpeedDialFile().c_str(), GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        return result;
    }
    char buffer[4096];
    for (DWORD read; ReadFile(file, buffer, sizeof(buffer), &read, nullptr) && read;)
    {
        bytes.append(buffer, read);
    }
    CloseHandle(file);
    std::wstring text(bytes.size(), 0);
    text.resize(MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()),
                                    &text[0], static_cast<int>(text.size())));
    JsonArray ^entries;
    if (!JsonArray::TryParse(Str(text), &entries))
    {
        return result;
    }
    for (unsigned i = 0; i < entries->Size; i++)
    {
        auto entry = entries->GetObjectAt(i);
        auto get = [entry](wchar_t const *name)
        { return Std(entry->GetNamedString(ref new String(name), L"")); };
        result.push_back({get(L"Name"), get(L"Number"), get(L"Kind"), get(L"ContactId"),
                          entry->GetNamedBoolean(L"Video", false)});
    }
    return result;
}

FavoritesViewModel::FavoritesViewModel()
{
    List = ref new ObjectList();
    for (auto &entry : LoadSpeedDial())
    {
        List->Append(ref new SpeedDialItem(entry));
    }
    InvokeContactChooser = COMMAND(FavoritesViewModel, OnInvokeContactChooser);
    DeleteItem = COMMAND(FavoritesViewModel, OnDeleteItem);
}

std::vector<Property> const &
FavoritesViewModel::Properties()
{
    static std::vector<Property> const all = {GET(FavoritesViewModel, DeleteItem, vm->DeleteItem)};
    return all;
}

/*++

Routine Description:

    Names and pictures may be different now.

--*/

void
FavoritesViewModel::OnPhoneChanged()
{
    for (unsigned i = 0; i < List->Size; i++)
    {
        auto item = safe_cast<SpeedDialItem ^>(List->GetAt(i));
        for (auto &person : Phone().People())
        {
            if (person.id == item->entry.contactId && person.name != item->entry.name)
            {
                auto entry = item->entry;
                entry.name = person.name;
                List->SetAt(i, ref new SpeedDialItem(entry));
                break;
            }
        }
    }
}

void
FavoritesViewModel::Save()
{
    using namespace Windows::Data::Json;
    auto entries = ref new JsonArray();
    for (Object ^object : List)
    {
        auto &from = safe_cast<SpeedDialItem ^>(object)->entry;
        auto entry = ref new JsonObject();
        auto set = [entry](wchar_t const *name, std::wstring const &value)
        { entry->Insert(ref new String(name), JsonValue::CreateStringValue(Str(value))); };
        set(L"Name", from.name);
        set(L"Number", from.number);
        set(L"Kind", from.kind);
        set(L"ContactId", from.contactId);
        entry->Insert(L"Video", JsonValue::CreateBooleanValue(from.video));
        entries->Append(entry);
    }
    auto text = Std(entries->Stringify());
    std::string bytes(text.size() * 3, 0);
    bytes.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                     &bytes[0], static_cast<int>(bytes.size()), nullptr, nullptr));
    auto file = CreateFile2(SpeedDialFile().c_str(), GENERIC_WRITE, 0, CREATE_ALWAYS, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        return;
    }
    DWORD written;
    WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
}

void
FavoritesViewModel::Add(SpeedDial const &entry)
{
    for (Object ^item : List)
    {
        if (SameNumber(safe_cast<SpeedDialItem ^>(item)->entry.number, entry.number))
        {
            return;
        }
    }
    if (List->Size >= 30)
    {
        ShowMessage(Text(L"IDS_FAVORITES_MAXREACHED_TITLE"),
                    Std(Text(L"IDS_FAVORITES_MAXREACHED_DESCRIPTION")),
                    Text(L"IDS_FAVORITES_MAXREACHED_CLOSE"));
        return;
    }
    List->Append(ref new SpeedDialItem(entry));
    Save();
    Notify({L"ListEmpty"});
}

void
FavoritesViewModel::OnDeleteItem(Object ^item)
{
    unsigned index;
    if (!List->IndexOf(item, &index))
    {
        return;
    }
    List->RemoveAt(index);
    Save();
    Notify({L"ListEmpty"});
}

void
FavoritesViewModel::OnInvokeContactChooser(Object ^)
{
    if (List->Size >= 30)
    {
        Add({});
        return;
    }
    auto picker = ref new ContactPicker();
    picker->SelectionMode = ContactSelectionMode::Fields;
    picker->DesiredFieldsWithContactFieldType->Append(ContactFieldType::PhoneNumber);
    picker->CommitButtonText = Text(L"IDS_FAVORITES_CONTACTCHOOSER_TITLE");
    create_task(picker->PickContactAsync())
        .then(
            [this](concurrency::task<Contact ^> picked)
            {
                try
                {
                    auto contact = picked.get();
                    if (!contact || !contact->Phones->Size)
                    {
                        return;
                    }
                    auto number = Std(contact->Phones->GetAt(0)->Number);
                    std::wstring kind;
                    for (auto &person : Phone().People())
                    {
                        for (auto &own : person.numbers)
                        {
                            if (SameNumber(own.number, number))
                            {
                                kind = own.kind;
                            }
                        }
                    }
                    Add({Std(contact->DisplayName), number, kind, Std(contact->Id)});
                }
                catch (Platform::Exception ^)
                {
                    ShowMessage(nullptr, Std(Text(L"IDS_MESSAGEBOXCONTENT_APPNOTEXIST")),
                                Text(L"IDS_OK_CONFIRM"));
                }
            },
            concurrency::task_continuation_context::use_current());
}

} // namespace CallsApp
