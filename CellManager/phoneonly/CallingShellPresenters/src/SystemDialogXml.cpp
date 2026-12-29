/*++

Module Name:

    SystemDialogXml.cpp

Abstract:

    The XML of a dialog. It starts from the template with a title and a line of text; the buttons, the text
    boxes and the check box go below "actions".

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <strsafe.h>
#include "SystemDialogObject.h"

using namespace ABI::Windows::Data::Xml::Dom;
using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;

namespace
{
const DWORD KindEmergency = 0;

const WCHAR Checked[] = L"Checked";
const WCHAR NotChecked[] = L"NotChecked";

const WCHAR FirstPrintable = 0x20;
const WCHAR LastPrintable = 0x7e;

//
// Writes only what fits, but counts everything
//
class EscapeWriter
{
public:
    EscapeWriter(PWSTR buffer, int capacity) : m_buffer(buffer), m_remaining(capacity), m_count(0)
    {
    }

    void Put(PCWSTR text, int length)
    {
        if (m_buffer != nullptr && m_remaining >= length)
        {
            memcpy(m_buffer, text, length * sizeof(WCHAR));
            m_buffer += length;
        }
        m_remaining -= length;
        m_count += length;
    }

    void PutReference(PCWSTR format, DWORD character, int length)
    {
        WCHAR text[16];
        StringCchPrintfW(text, ARRAYSIZE(text), format, character);
        Put(text, length);
    }

    void PutCharacter(WCHAR character)
    {
        if (character >= FirstPrintable && character <= LastPrintable)
        {
            Put(&character, 1);
        }
        else
        {
            PutReference(L"&#x%04X;", character, 8);
        }
    }

    //
    // 0 if the buffer was too small
    //
    int Count() const
    {
        return m_buffer != nullptr && m_remaining < 0 ? 0 : m_count;
    }

private:
    PWSTR m_buffer;
    int m_remaining;
    int m_count;
};

//
// Half of a surrogate pair waits in high for the other half. As in the original '<', '>' and '&' do not end
// the wait, so a lonely one comes out behind them.
//
int EscapeXml(PCWSTR text, size_t length, PWSTR buffer, int capacity)
{
    EscapeWriter writer(buffer, capacity);
    WCHAR high = 0;
    for (size_t index = 0; index < length; index++)
    {
        WCHAR character = text[index];
        if (character == L'<')
        {
            writer.Put(L"&lt;", 4);
        }
        else if (character == L'>')
        {
            writer.Put(L"&gt;", 4);
        }
        else if (character == L'&')
        {
            writer.Put(L"&amp;", 5);
        }
        else if (IS_HIGH_SURROGATE(character))
        {
            if (high != 0)
            {
                writer.PutCharacter(high);
            }
            high = character;
        }
        else if (high != 0 && IS_LOW_SURROGATE(character))
        {
            DWORD pair = 0x10000 + ((high - HIGH_SURROGATE_START) << 10) + (character - LOW_SURROGATE_START);
            writer.PutReference(L"&#x%06X;", pair, 10);
            high = 0;
        }
        else
        {
            if (high != 0)
            {
                writer.PutCharacter(high);
                high = 0;
            }
            writer.PutCharacter(character);
        }
    }
    if (high != 0)
    {
        writer.PutCharacter(high);
    }
    return writer.Count();
}

HRESULT EscapeText(Text *text)
{
    if (text->IsEmpty())
    {
        return S_OK;
    }

    size_t length = wcslen(text->Get());
    int needed = EscapeXml(text->Get(), length, nullptr, 0);
    Text escaped;
    if (!escaped.Reserve(needed))
    {
        return E_OUTOFMEMORY;
    }
    if (EscapeXml(text->Get(), length, escaped.Buffer(), needed) < needed)
    {
        return E_UNEXPECTED;
    }
    escaped.Buffer()[needed] = L'\0';
    escaped.ReleaseBuffer();
    return text->Assign(escaped) ? S_OK : E_OUTOFMEMORY;
}

HRESULT EscapeList(TextList *list)
{
    TextList escaped;
    for (const TextList::Node *entry = list->First(); entry != nullptr; entry = entry->Next)
    {
        Text text;
        if (!text.Assign(entry->Value))
        {
            return E_OUTOFMEMORY;
        }
        HRESULT hr = EscapeText(&text);
        if (FAILED(hr))
        {
            return hr;
        }
        if (!escaped.Append(text))
        {
            return E_OUTOFMEMORY;
        }
    }
    return list->Assign(escaped) ? S_OK : E_OUTOFMEMORY;
}

HStringReference MakeReference(PCWSTR text)
{
    return HStringReference(text, static_cast<unsigned int>(wcslen(text)));
}

HRESULT SetAttribute(IXmlElement *element, PCWSTR name, PCWSTR value)
{
    HRESULT hr = element->SetAttribute(MakeReference(name).Get(), MakeReference(value).Get());
    return FAILED(hr) ? hr : S_OK;
}

HRESULT AppendChild(IXmlNode *parent, IUnknown *child)
{
    ComPtr<IXmlNode> node;
    ComPtr<IXmlNode> appended;
    HRESULT hr;
    if (FAILED(hr = child->QueryInterface(IID_PPV_ARGS(&node))) ||
        FAILED(hr = parent->AppendChild(node.Get(), &appended)))
    {
        return hr;
    }
    return S_OK;
}
}

HRESULT EscapeDialogTexts(DialogInfo *info)
{
    HRESULT hr;
    if (FAILED(hr = EscapeText(&info->Title)) ||
        FAILED(hr = EscapeText(&info->Body)) ||
        FAILED(hr = EscapeText(&info->Text40)) ||
        FAILED(hr = EscapeText(&info->Text60)) ||
        FAILED(hr = EscapeList(&info->List88)) ||
        FAILED(hr = EscapeText(&info->TextB8)) ||
        FAILED(hr = EscapeText(&info->TextD8)) ||
        FAILED(hr = EscapeText(&info->Text100)) ||
        FAILED(hr = EscapeText(&info->Text120)) ||
        FAILED(hr = EscapeList(&info->Buttons)) ||
        FAILED(hr = EscapeText(&info->Text160)) ||
        FAILED(hr = EscapeText(&info->Text180)) ||
        FAILED(hr = EscapeText(&info->Text1A0)) ||
        FAILED(hr = EscapeText(&info->Text1C0)) ||
        FAILED(hr = EscapeText(&info->Sound)) ||
        FAILED(hr = EscapeText(&info->Text200)) ||
        FAILED(hr = EscapeText(&info->Text220)))
    {
        return hr;
    }
    return S_OK;
}

HRESULT SystemDialog::BuildXml()
{
    HRESULT hr;
    if (FAILED(hr = SetScenario()) ||
        FAILED(hr = SetLine(0, m_info.Title)) ||
        FAILED(hr = SetLine(1, m_info.Body)) ||
        FAILED(hr = AddActions()) ||
        FAILED(hr = AddTextBoxes()) ||
        FAILED(hr = AddCheckBox()) ||
        FAILED(hr = AddButtons()) ||
        FAILED(hr = AddSound()))
    {
        return hr;
    }
    return S_OK;
}

HRESULT SystemDialog::SetScenario()
{
    Node toast;
    Element element;
    HRESULT hr;
    if (FAILED(hr = SelectToast(&toast)) ||
        FAILED(hr = toast.As(&element)) ||
        FAILED(hr = SetAttribute(element.Get(), L"scenario", L"systemDialog")))
    {
        return hr;
    }
    return m_kind == KindEmergency ? SetAttribute(element.Get(), L"systemDialogImportance", L"emergency") : S_OK;
}

HRESULT SystemDialog::AddActions()
{
    Element actions;
    Node toast;
    HRESULT hr;
    if (FAILED(hr = CreateElement(L"actions", &actions)) || FAILED(hr = SelectToast(&toast)))
    {
        return hr;
    }
    return AppendChild(toast.Get(), actions.Get());
}

//
// The title is always there, see Initialize()
//
HRESULT SystemDialog::SetLine(UINT32 index, const Text &text)
{
    ComPtr<IXmlNodeList> lines;
    HRESULT hr = m_xml->GetElementsByTagName(HStringReference(L"text").Get(), &lines);
    if (FAILED(hr))
    {
        return hr;
    }
    if (text.IsEmpty())
    {
        return S_OK;
    }
    Node line;
    ComPtr<IXmlText> content;
    if (FAILED(hr = lines->Item(index, &line)) ||
        FAILED(hr = m_xml->CreateTextNode(MakeReference(text.Get()).Get(), &content)))
    {
        return hr;
    }
    return AppendChild(line.Get(), content.Get());
}

//
// The last button is a hidden one for the link of the dialog
//
HRESULT SystemDialog::AddButtons()
{
    Node actions;
    HRESULT hr = GetActions(&actions);
    if (FAILED(hr))
    {
        return hr;
    }

    for (const TextList::Node *entry = m_info.Buttons.First(); entry != nullptr; entry = entry->Next)
    {
        Element button;
        if (FAILED(hr = CreateButton(entry->Value, entry->Value.Get(), &button)) ||
            FAILED(hr = AppendChild(actions.Get(), button.Get())))
        {
            return hr;
        }
    }

    Text name;
    if (!name.Assign(L"HyperlinkButton"))
    {
        return E_OUTOFMEMORY;
    }
    Element link;
    if (FAILED(hr = CreateButton(name, L"", &link)) ||
        FAILED(hr = SetAttribute(link.Get(), L"hint-visible", L"false")) ||
        FAILED(hr = SetAttribute(link.Get(), L"hint-groupId", L"SystemDialogHyperlink")))
    {
        return hr;
    }
    return AppendChild(actions.Get(), link.Get());
}

HRESULT SystemDialog::AddTextBoxes()
{
    if (!HasTextBox1() && !HasTextBox2())
    {
        return S_OK;
    }
    Node actions;
    HRESULT hr;
    if (FAILED(hr = GetActions(&actions)) ||
        (HasTextBox1() && FAILED(hr = AddTextBox(m_info.TextB8, actions.Get()))) ||
        (HasTextBox2() && FAILED(hr = AddTextBox(m_info.Text100, actions.Get()))))
    {
        return hr;
    }
    return S_OK;
}

HRESULT SystemDialog::AddTextBox(const Text &name, IXmlNode *actions)
{
    Element input;
    HRESULT hr;
    if (FAILED(hr = CreateElement(L"input", &input)) ||
        FAILED(hr = SetAttribute(input.Get(), L"type", L"text")) ||
        FAILED(hr = SetAttribute(input.Get(), L"id", name.Get())) ||
        FAILED(hr = SetAttribute(input.Get(), L"title", name.Get())) ||
        FAILED(hr = SetAttribute(input.Get(), L"hint-visible", L"true")))
    {
        return hr;
    }
    return AppendChild(actions, input.Get());
}

//
// A choice between two entries. The first is the one that is not chosen yet, and only it has a text.
//
HRESULT SystemDialog::AddCheckBox()
{
    if (m_info.Text60.IsEmpty())
    {
        return S_OK;
    }

    PCWSTR current = m_info.Value80 != 0 ? Checked : NotChecked;
    PCWSTR other = m_info.Value80 != 0 ? NotChecked : Checked;
    Node actions;
    Element input;
    Element first;
    Element second;
    Node inputNode;
    HRESULT hr;
    if (FAILED(hr = GetActions(&actions)) ||
        FAILED(hr = CreateElement(L"input", &input)) ||
        FAILED(hr = SetAttribute(input.Get(), L"type", L"selection")) ||
        FAILED(hr = SetAttribute(input.Get(), L"id", m_info.Text60.Get())) ||
        FAILED(hr = SetAttribute(input.Get(), L"hint-selectionType", L"checkbox")) ||
        FAILED(hr = SetAttribute(input.Get(), L"defaultInput", current)) ||
        FAILED(hr = SetAttribute(input.Get(), L"hint-visible", L"true")) ||
        FAILED(hr = CreateSelection(other, m_info.Text60.Get(), &first)) ||
        FAILED(hr = CreateSelection(current, L"", &second)) ||
        FAILED(hr = input.As(&inputNode)) ||
        FAILED(hr = AppendChild(inputNode.Get(), first.Get())) ||
        FAILED(hr = AppendChild(inputNode.Get(), second.Get())))
    {
        return hr;
    }
    return AppendChild(actions.Get(), input.Get());
}

//
// The sound of the dialog only says that there is one; the original always plays the default
//
HRESULT SystemDialog::AddSound()
{
    if (m_info.Sound.IsEmpty())
    {
        return S_OK;
    }
    Element audio;
    Node toast;
    HRESULT hr;
    if (FAILED(hr = CreateElement(L"audio", &audio)) ||
        FAILED(hr = SetAttribute(audio.Get(), L"src", L"ms-winsoundevent:Notification.Default")) ||
        FAILED(hr = SetAttribute(audio.Get(), L"loop", L"false")) ||
        FAILED(hr = SetAttribute(audio.Get(), L"silent", L"false")) ||
        FAILED(hr = SelectToast(&toast)))
    {
        return hr;
    }
    return AppendChild(toast.Get(), audio.Get());
}

HRESULT SystemDialog::SelectToast(Node *toast)
{
    ComPtr<IXmlNodeSelector> selector;
    HRESULT hr;
    if (FAILED(hr = m_xml.As(&selector)) ||
        FAILED(hr = selector->SelectSingleNode(HStringReference(L"/toast").Get(), toast->GetAddressOf())))
    {
        return hr;
    }
    return S_OK;
}

HRESULT SystemDialog::GetActions(Node *actions)
{
    ComPtr<IXmlNodeList> list;
    UINT32 count = 0;
    HRESULT hr;
    if (FAILED(hr = m_xml->GetElementsByTagName(HStringReference(L"actions").Get(), &list)) ||
        FAILED(hr = list->get_Length(&count)))
    {
        return hr;
    }
    if (count != 1)
    {
        return E_UNEXPECTED;
    }
    hr = list->Item(0, actions->GetAddressOf());
    return FAILED(hr) ? hr : S_OK;
}

HRESULT SystemDialog::CreateElement(PCWSTR name, Element *element)
{
    HRESULT hr = m_xml->CreateElement(MakeReference(name).Get(), element->GetAddressOf());
    return FAILED(hr) ? hr : S_OK;
}

HRESULT SystemDialog::CreateSelection(PCWSTR id, PCWSTR content, Element *selection)
{
    HRESULT hr;
    if (FAILED(hr = CreateElement(L"selection", selection)) ||
        FAILED(hr = SetAttribute(selection->Get(), L"id", id)) ||
        FAILED(hr = SetAttribute(selection->Get(), L"content", content)))
    {
        return hr;
    }
    return S_OK;
}

HRESULT SystemDialog::CreateButton(const Text &name, PCWSTR content, Element *button)
{
    HRESULT hr = CreateElement(L"action", button);
    if (FAILED(hr))
    {
        return hr;
    }
    Text arguments;
    if (!arguments.Append(name.Get(), name.Length()) || !arguments.Append(L"$") ||
        !arguments.Append(m_eventName.Get(), m_eventName.Length()))
    {
        return E_OUTOFMEMORY;
    }
    if (FAILED(hr = SetAttribute(button->Get(), L"activationType", L"Background")) ||
        FAILED(hr = SetAttribute(button->Get(), L"arguments", arguments.Get())) ||
        FAILED(hr = SetAttribute(button->Get(), L"content", content)))
    {
        return hr;
    }
    return S_OK;
}

bool SystemDialog::HasTextBox1() const
{
    return m_info.ValuesA4[0] != 0 && m_info.ValuesA4[3] == 0;
}

bool SystemDialog::HasTextBox2() const
{
    return m_info.ValuesA4[1] != 0;
}
