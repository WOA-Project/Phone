/*++

Module Name:

    Memory.cpp

Abstract:

    Memory for the RPC runtime, on the side of the client

Environment:

    User mode, ARM64

--*/

#include "Client.h"

//
// The structures of the interface go to the callers of PhoneOm.dll as they are, who free with LocalFree.
//
void *__RPC_USER MIDL_user_allocate(size_t size)
{
    return LocalAlloc(LPTR, size);
}

void __RPC_USER MIDL_user_free(void *memory)
{
    LocalFree(memory);
}
