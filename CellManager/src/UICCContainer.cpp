/*++

Module Name:

    UICCContainer.cpp

Abstract:

    Keeps the applications of a SIM card, those that can register on a network
    (lines) apart from the others.

--*/

#include "pch.h"
#include "UICCContainer.h"

void CUICCContainer::AddUiccApp(IUICCApp *app)
{
    ATL::CComQIPtr<ILine> line(app);

    if (line != nullptr)
    {
        m_lines.push_back(line);
    }
    else
    {
        m_apps.push_back(app);
    }
}

void CUICCContainer::RemoveUiccApp(IUICCApp *app)
{
    ATL::CComQIPtr<ILine> line(app);

    if (line != nullptr)
    {
        for (auto it = m_lines.begin(); it != m_lines.end(); ++it)
        {
            if (it->p == line.p)
            {
                m_lines.erase(it);
                break;
            }
        }
    }
    else
    {
        for (auto it = m_apps.begin(); it != m_apps.end(); ++it)
        {
            if (it->p == app)
            {
                m_apps.erase(it);
                break;
            }
        }
    }
}

void CUICCContainer::GetUiccApps(std::vector<CComPtr<IUICCApp>>& apps)
{
    apps.clear();
    apps.reserve(m_lines.size() + m_apps.size());

    //
    // ILine begins with the methods of IUICCApp.
    //
    for (const CComPtr<ILine>& line : m_lines)
    {
        apps.push_back(reinterpret_cast<IUICCApp *>(line.p));
    }
    apps.insert(apps.end(), m_apps.begin(), m_apps.end());
}

HRESULT CUICCContainer::GetIccId(BYTE *iccId, ULONG *iccIdSize)
{
    HRESULT hr = S_OK;
    std::vector<CComPtr<ILine>> lines = GetLines();

    if (lines.empty())
    {
        hr = E_FAIL;
    }
    else if (lines.size() == 1)
    {
        hr = lines[0]->GetUiccId(iccId, iccIdSize);
    }
    else
    {
        //
        // The first line that is not the CDMA part (RUIM) of the card tells the number.
        //
        ULONG i;
        for (i = 0; i < lines.size(); ++i)
        {
            RILUICCAPPTYPE type = RIL_UICCAPPTYPE_UNKNOWN;
            lines[i]->GetType(&type);
            if (type != RIL_UICCAPPTYPE_MF_RUIM)
            {
                hr = lines[i]->GetUiccId(iccId, iccIdSize);
                break;
            }
        }
        CELL_ASSERT(i != lines.size());
    }
    return hr;
}
