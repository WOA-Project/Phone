/*++

Module Name:

    UICCContainer.h

Abstract:

    A SIM card and its applications.

--*/

#pragma once

class CUICCContainer
{
public:
    explicit CUICCContainer(IUICC *uicc) :
        m_fetchStarted(false), m_fetchDone(false), m_isVirtualCard(false), m_uicc(uicc)
    {
    }

    void AddUiccApp(IUICCApp *app);
    void RemoveUiccApp(IUICCApp *app);
    void GetUiccApps(std::vector<CComPtr<IUICCApp>>& apps);
    HRESULT GetIccId(BYTE *iccId, ULONG *iccIdSize);

    std::vector<CComPtr<ILine>> GetLines() const { return m_lines; }

    //
    // The modem container keeps the state of the card here.
    //
    bool m_fetchStarted;                        // 0x00, RegisterForChanges was called
    bool m_fetchDone;                           // 0x01, all applications are known
    bool m_isVirtualCard;                       // 0x02
    std::vector<CComPtr<ILine>> m_lines;        // 0x08, applications that can register on a network
    std::vector<CComPtr<IUICCApp>> m_apps;      // 0x20, the others
    std::unique_ptr<char[]> m_pin;              // 0x38, PIN1 as the user entered it
    CComPtr<IUICC> m_uicc;                      // 0x40
};

static_assert(sizeof(CUICCContainer) == 0x48, "CUICCContainer");
