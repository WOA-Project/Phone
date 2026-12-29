/*++

Module Name:

    PrivacyRoute.h

Abstract:

    Classify Messaging startup failures and select the original error page
    resources and settings URI. The caller owns the window and dialog.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include <cstdint>

namespace Microsoft::Apps::Messaging::Privacy
{

enum class InitializationTask
{
    LineManager = 1,
    MessageStore = 2,
    ContactStore = 3,
    PhoneNumberFormatting = 4
};

enum class ErrorType
{
    NoAccessToChatStore = 0,
    NoAccessToContactStore = 1
};

enum class Completion
{
    Succeeded,
    Canceled,
    Faulted
};

//
// The original awaits Task.WhenAll. Faults precede cancellations.
// Among faults, or among cancellations, registration order wins.
//
inline bool
PreferFailure(Completion first,
              Completion next)
{
    return next != Completion::Succeeded &&
           (first == Completion::Succeeded ||
            (first == Completion::Canceled && next == Completion::Faulted));
}

struct Dialog
{
    wchar_t const *title;
    wchar_t const *content;
    wchar_t const *primaryButtonText;
    wchar_t const *settings;
};

//
// The native store getters throw OperationCanceledException on a null
// store. Their callers observe E_ABORT. The other comparison in all
// three handlers is CO_E_SERVER_EXEC_FAILURE, despite the log label.
//
inline constexpr std::uint32_t StoreAborted = 0x80004004u;
inline constexpr std::uint32_t ServerExecutionFailed = 0x80080005u;

inline bool
TryGetErrorType(InitializationTask task,
                std::uint32_t result,
                ErrorType &error)
{
    if (result != StoreAborted && result != ServerExecutionFailed)
    {
        return false;
    }

    switch (task)
    {
    case InitializationTask::LineManager:
    case InitializationTask::MessageStore:
        error = ErrorType::NoAccessToChatStore;
        return true;

    case InitializationTask::ContactStore:
        error = ErrorType::NoAccessToContactStore;
        return true;

    default:
        return false;
    }
}

inline Dialog const *
DialogFor(ErrorType error)
{
    static Dialog const chat = {
        L"ChatStorePrivacyFailure_Title",
        L"ChatStorePrivacyFailure_Content",
        L"ChatStorePrivacyFailure_PrimaryButtonText",
        L"ms-settings:privacy-messaging"
    };

    static Dialog const contact = {
        L"ContactStorePrivacyFailure_Title",
        L"ContactStorePrivacyFailure_Content",
        L"ContactStorePrivacyFailure_PrimaryButtonText",
        L"ms-settings:privacy-contacts"
    };

    switch (error)
    {
    case ErrorType::NoAccessToChatStore:
        return &chat;

    case ErrorType::NoAccessToContactStore:
        return &contact;

    default:
        return nullptr;
    }
}

//
// The WinRT value of ContentDialogResult::Primary is one. Back, Escape
// and other dismissals must leave Settings closed.
//
inline wchar_t const *
SettingsFor(ErrorType error,
            int dialogResult)
{
    auto dialog = DialogFor(error);

    return dialog && dialogResult == 1 ? dialog->settings : nullptr;
}

} // namespace Microsoft::Apps::Messaging::Privacy
