/*++

Module Name:

    SystemDialogObject.h

Abstract:

    The object behind ISystemDialog (DialogInfo.h). The dialog is a notification with the scenario
    "systemDialog". A thread shows it and waits for a named event, which PhoneOm sets when the user has chosen.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <map>
#include <string>
#include <windows.data.xml.dom.h>
#include <windows.ui.notifications.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <wrl/wrappers/corewrappers.h>
#include "DialogInfo.h"

//
// What the notification sent back. Input is a pair of name and value.
//
struct NotificationInput
{
    PWSTR Name;
    PWSTR Value;
};

struct NotificationPayload
{
    Text Arguments;
    std::map<std::wstring, std::wstring> Inputs;
};

//
// Object 180059008, 960 bytes, table 18007b920. Slot 16 is its destructor.
//
class SystemDialog : public Microsoft::WRL::RuntimeClass<
                         Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, ISystemDialog>
{
public:
    ~SystemDialog();

    HRESULT RuntimeClassInitialize();                               // 180053818

    IFACEMETHODIMP Initialize(DWORD kind, const DialogInfo *info) override;
    IFACEMETHODIMP Show() override;
    IFACEMETHODIMP ShowAndWait(DialogResult *result) override;
    IFACEMETHODIMP GetClosedEvent(HANDLE *event) override;
    IFACEMETHODIMP GetResult(DialogResult *result) override;
    IFACEMETHODIMP Close() override;

private:
    typedef Microsoft::WRL::ComPtr<ABI::Windows::Data::Xml::Dom::IXmlNode> Node;
    typedef Microsoft::WRL::ComPtr<ABI::Windows::Data::Xml::Dom::IXmlElement> Element;

    //
    // The thread
    //
    static DWORD WINAPI ThreadStart(void *parameter);               // 180054040
    HRESULT RunThread();
    HRESULT WaitForResult(DialogResult *result);                    // 180054840, slot 9
    HRESULT StartThread();                                          // 180053ed0, slot 10
    HRESULT ShowToast();                                            // 1800544c0, slot 11
    HRESULT WaitForCallback();                                      // 180054bc0, slot 12
    HRESULT ReadResult();                                           // 180054e10, slot 13
    HRESULT MakeEventName();                                        // 180054350, slot 14
    HRESULT ReadPayload();                                          // 180054ec0, slot 30
    HRESULT EvaluatePayload();                                      // 180054f50, slot 31

    //
    // The XML of the notification
    //
    HRESULT BuildXml();                                             // the last part of 180053b30
    HRESULT SetScenario();                                          // 180055780, slot 20
    HRESULT AddActions();                                           // 180055a90, slot 21
    HRESULT SetLine(UINT32 index, const Text &text);                // 180055d50, 180056040, slots 22 and 23
    HRESULT AddButtons();                                           // 180057590, slot 24
    HRESULT AddTextBoxes();                                         // 180056360, slot 25
    HRESULT AddTextBox(const Text &name, ABI::Windows::Data::Xml::Dom::IXmlNode *actions); // 180056610, slot 26
    HRESULT AddCheckBox();                                          // 180056a10, slot 27
    HRESULT AddSound();                                             // 180058210, slot 28

    HRESULT SelectToast(Node *toast);
    HRESULT GetActions(Node *actions);
    HRESULT CreateElement(PCWSTR name, Element *element);
    HRESULT CreateSelection(PCWSTR id, PCWSTR content, Element *selection);
    HRESULT CreateButton(const Text &name, PCWSTR content, Element *button);

    bool HasTextBox1() const;                                       // 180056340
    bool HasTextBox2() const;                                       // the same code as 18001be50

    Text m_eventName;                                               // 0x040
    DialogInfo m_info;                                              // 0x060
    DWORD m_kind = 0;                                               // 0x2b8
    Microsoft::WRL::ComPtr<ABI::Windows::Data::Xml::Dom::IXmlDocument> m_xml;               // 0x2c0
    Microsoft::WRL::ComPtr<ABI::Windows::UI::Notifications::IToastNotification> m_toast;    // 0x2c8
    Microsoft::WRL::ComPtr<ABI::Windows::UI::Notifications::IToastNotifier> m_notifier;     // 0x2d0
    Microsoft::WRL::ComPtr<ABI::Windows::UI::Notifications::IToastNotificationManagerStatics> m_manager; // 0x2d8
    NotificationPayload m_payload;                                  // 0x2e0
    DialogResult m_result;                                          // 0x328
    Microsoft::WRL::Wrappers::Event m_closed;                       // 0x388
    Microsoft::WRL::Wrappers::Event m_cancel;                       // 0x390
    Microsoft::WRL::Wrappers::HandleT<Microsoft::WRL::Wrappers::HandleTraits::HANDLENullTraits> m_thread; // 0x398
    DWORD m_threadId = 0;                                           // 0x3a0
    Microsoft::WRL::Wrappers::SRWLock m_resultLock;                 // 0x3a8
    volatile bool m_isClosed = false;                               // 0x3b0
};

//
// Text for XML. Everything but printable ASCII becomes a character reference.
//
HRESULT EscapeDialogTexts(DialogInfo *info);                        // 180055160, slot 17
