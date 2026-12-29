/*++

Module Name:

    DiagnosisText.cpp

Abstract:

    Recovered from DiagnosisTextParser of wwancfg.dll, build 22631.

Environment:

    User mode, ARM64

--*/

#include "DiagnosisText.h"
#include <msxml6.h>
#include <wrl/client.h>
#pragma comment(lib, "msxml6.lib")
#pragma comment(lib, "oleaut32.lib")

using Microsoft::WRL::ComPtr;

namespace
{
//
// The texts are in CDATA sections. This stands for the end of one inside a text.
//
const WCHAR CloseSymbol[] = L"__CDATA_XML_CLOSE_SYMBOL__";
const WCHAR CloseText[] = L"]]>";

class Bstr
{
public:
    explicit Bstr(PCWSTR text = nullptr) : m_text((text != nullptr) ? SysAllocString(text) : nullptr) {}
    ~Bstr() { SysFreeString(m_text); }
    Bstr(const Bstr&) = delete;
    Bstr& operator=(const Bstr&) = delete;
    BSTR Get() const { return m_text; }
    BSTR *Put() { return &m_text; }

private:
    BSTR m_text;
};

HRESULT ReadValue(IXMLDOMNode *parent, PCWSTR name, std::wstring& value)
{
    const Bstr query(name);
    if (query.Get() == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    ComPtr<IXMLDOMNode> node;
    HRESULT hr = parent->selectSingleNode(query.Get(), &node);
    if (hr != S_OK)
    {
        return (hr == S_FALSE) ? E_INVALIDARG : hr;
    }
    Bstr text;
    hr = node->get_text(text.Put());
    if (FAILED(hr))
    {
        return hr;
    }
    value.assign((text.Get() != nullptr) ? text.Get() : L"");
    for (size_t at = 0; (at = value.find(CloseSymbol, at)) != std::wstring::npos; at += ARRAYSIZE(CloseText) - 1)
    {
        value.replace(at, ARRAYSIZE(CloseSymbol) - 1, CloseText);
    }
    return S_OK;
}

//
// Nobody uses the pairs here, but a text with a broken one does not count.
//
HRESULT CheckPairs(IXMLDOMNode *parent, PCWSTR name)
{
    const Bstr query(name);
    if (query.Get() == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    ComPtr<IXMLDOMNode> list;
    HRESULT hr = parent->selectSingleNode(query.Get(), &list);
    if (hr != S_OK)
    {
        return (hr == S_FALSE) ? S_OK : hr;
    }
    ComPtr<IXMLDOMNodeList> children;
    hr = list->get_childNodes(&children);
    while (SUCCEEDED(hr))
    {
        ComPtr<IXMLDOMNode> child;
        hr = children->nextNode(&child);
        if (FAILED(hr) || (hr == S_FALSE) || (child == nullptr))
        {
            break;
        }
        DOMNodeType type = NODE_ELEMENT;
        hr = child->get_nodeType(&type);
        if (SUCCEEDED(hr) && (type == NODE_ELEMENT))
        {
            std::wstring text;
            hr = ReadValue(child.Get(), L"Name", text);
            if (SUCCEEDED(hr))
            {
                hr = ReadValue(child.Get(), L"Value", text);
            }
        }
    }
    return FAILED(hr) ? hr : S_OK;
}
}

DiagnosisText ReadDiagnosisText(PCWSTR xml)
{
    ComPtr<IXMLDOMDocument> document;
    if (FAILED(CoCreateInstance(__uuidof(DOMDocument60), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&document))))
    {
        return {};
    }
    document->put_async(VARIANT_FALSE);
    const Bstr source(xml);
    VARIANT_BOOL loaded = VARIANT_FALSE;
    if ((source.Get() == nullptr) || FAILED(document->loadXML(source.Get(), &loaded)) || (loaded == VARIANT_FALSE))
    {
        return {};
    }
    ComPtr<IXMLDOMElement> root;
    DiagnosisText text;
    if (FAILED(document->get_documentElement(&root)) || (root == nullptr) ||
        FAILED(ReadValue(root.Get(), L"Title", text.Title)) ||
        FAILED(ReadValue(root.Get(), L"Description", text.Description)) ||
        FAILED(CheckPairs(root.Get(), L"Parameters")) || FAILED(CheckPairs(root.Get(), L"Extensions")))
    {
        return {};
    }
    return text;
}
