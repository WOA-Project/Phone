/*++

Module Name:

    SecurityRuntime.c

Abstract:

    Desktop stand-in for the phone's SecurityRuntime.dll.

    The phone's DLL forwards these two functions to SecRuntime.dll, which passes them on to the
    accesshlpr API set (sechost.dll). Desktop Windows has that API set but not the two DLLs, so
    this one calls it directly.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

__declspec(dllimport) long __stdcall
QueryTransientObjectSecurityDescriptor(int ObjectType,
                                       const unsigned short *ObjectPath,
                                       void **SecurityDescriptor);

__declspec(dllimport) void __stdcall
FreeTransientObjectSecurityDescriptor(void *SecurityDescriptor);

long __stdcall
ShimQuery(int ObjectType,
          const unsigned short *ObjectPath,
          void **SecurityDescriptor)
{
    return QueryTransientObjectSecurityDescriptor(ObjectType, ObjectPath, SecurityDescriptor);
}

void __stdcall
ShimFree(void *SecurityDescriptor)
{
    FreeTransientObjectSecurityDescriptor(SecurityDescriptor);
}
