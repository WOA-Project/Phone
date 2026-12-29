/*++

Module Name:

    WnfPublisher.h

Abstract:

    A state of the system (WNF) together with the value last published.

--*/

#pragma once

class WnfRepository
{
public:
    static HRESULT _ReadValue(
        WNF_STATE_NAME stateName, void *buffer, ULONG bufferSize, ULONG& valueSize, WNF_TYPE_ID *typeId);

    static HRESULT _WriteValue(
        WNF_STATE_NAME stateName, const void *buffer, ULONG bufferSize, WNF_TYPE_ID *typeId);

    static HRESULT _CreateState(
        WNF_STATE_NAME& stateName,
        WNF_STATE_NAME_LIFETIME lifetime,
        WNF_DATA_SCOPE scope,
        PSECURITY_DESCRIPTOR securityDescriptor,
        ULONG maximumSize,
        BOOLEAN persistData,
        WNF_TYPE_ID *typeId);

    static HRESULT _DeleteState(WNF_STATE_NAME& stateName);

    static NTSTATUS NTAPI _WnfQueryUserCallback(
        WNF_STATE_NAME stateName,
        ULONG changeStamp,
        WNF_TYPE_ID *typeId,
        void *context,
        const void *buffer,
        ULONG bufferSize);

    //
    // All notifications CellManager subscribes to arrive one after the other.
    //
    static ULONG s_SerializationGroup;
};

//
// The security descriptor of a state that is created, by the name of its type.
//
HRESULT QueryWnfSecurityDescriptor(PCWSTR typeName, PSECURITY_DESCRIPTOR *securityDescriptor);

template <typename T>
class CWnfPublisher
{
public:
    explicit CWnfPublisher(WNF_STATE_NAME stateName) : m_StateName(stateName), m_Data{}, m_fPublished(false)
    {
    }

    //
    // Makes a new state and returns its name.
    //
    static HRESULT Create(
        CWnfPublisher<T> **publisher, WNF_STATE_NAME *stateName, PCWSTR typeName, BOOLEAN persistData = FALSE)
    {
        PSECURITY_DESCRIPTOR securityDescriptor = nullptr;
        WNF_STATE_NAME newState;

        if (publisher == nullptr)
        {
            return E_INVALIDARG;
        }

        HRESULT hr = QueryWnfSecurityDescriptor(typeName, &securityDescriptor);
        if (FAILED(hr))
        {
            return hr;
        }

        hr = WnfRepository::_CreateState(
            newState, WnfTemporaryStateName, WnfDataScopeSystem, securityDescriptor, sizeof(T), persistData, nullptr);
        if (securityDescriptor != nullptr)
        {
            FreeTransientObjectSecurityDescriptor(securityDescriptor);
        }
        if (SUCCEEDED(hr))
        {
            CWnfPublisher<T> *created = new (std::nothrow) CWnfPublisher<T>(newState);
            if (created == nullptr)
            {
                return E_OUTOFMEMORY;
            }
            *publisher = created;
            if (stateName != nullptr)
            {
                *stateName = newState;
            }
        }
        return hr;
    }

    //
    // Reads the state with the given name, or makes one if the name is empty.
    //
    static HRESULT LoadOrCreate(
        std::unique_ptr<CWnfPublisher<T>>& publisher,
        WNF_STATE_NAME *stateName,
        PCWSTR typeName,
        BOOLEAN persistData = FALSE)
    {
        std::unique_ptr<CWnfPublisher<T>> loaded;
        HRESULT hr = E_INVALIDARG;

        if (stateName != nullptr)
        {
            if ((stateName->Data[0] != 0) && (stateName->Data[1] != 0))
            {
                loaded.reset(new (std::nothrow) CWnfPublisher<T>(*stateName));
                if (loaded == nullptr)
                {
                    return E_OUTOFMEMORY;
                }
                hr = loaded->Read();
            }
            else
            {
                CWnfPublisher<T> *created = nullptr;
                hr = Create(&created, stateName, typeName, persistData);
                loaded.reset(created);
            }
            if (SUCCEEDED(hr))
            {
                publisher = std::move(loaded);
            }
        }
        return hr;
    }

    HRESULT Read()
    {
        ULONG valueSize = 0;
        HRESULT hr = WnfRepository::_ReadValue(m_StateName, &m_Data, sizeof(T), valueSize, nullptr);
        if (SUCCEEDED(hr))
        {
            m_fPublished = (valueSize != 0);
        }
        return hr;
    }

    HRESULT Publish()
    {
        HRESULT hr = WnfRepository::_WriteValue(m_StateName, &m_Data, sizeof(T), nullptr);
        if (SUCCEEDED(hr))
        {
            m_fPublished = true;
        }
        return hr;
    }

    HRESULT Publish(const T& data)
    {
        m_Data = data;
        return Publish();
    }

    const WNF_STATE_NAME m_StateName;   // 0x00
    T m_Data;                           // 0x08
    bool m_fPublished;                  // after the data: the state has a value
};
