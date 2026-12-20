// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// Windows 7 supplies the native locks, FLS, VEH, thread pool and ETW APIs.
// Reuse only the post-Windows-7 adapters, rather than the NT5 runtime fallbacks.
#include "../../nativeaot/BuildIntegration/WinNt6Compat.c"

// Managed P/Invokes need the same console state as direct native calls. Limit
// substitution to known system modules; application exports remain untouched.
FARPROC WINAPI CoreCLRLegacyGetProcAddress(HMODULE module, const char *name)
{
    FARPROC result = GetProcAddress(module, name);
    DWORD error = GetLastError();
    if (module == NULL || (ULONG_PTR)name <= 0xffff) {
        SetLastError(error);
        return result;
    }

#define LEGACY_ENTRY(function) if (strcmp(name, #function) == 0) { SetLastError(error); return (FARPROC)compat_##function; }
    if (module == GetModuleHandleW(L"kernel32.dll") || module == GetModuleHandleW(L"kernelbase.dll")) {
        if (strcmp(name, "GetProcAddress") == 0) {
            SetLastError(error);
            return (FARPROC)CoreCLRLegacyGetProcAddress;
        }
        LEGACY_ENTRY(GetConsoleMode)
        LEGACY_ENTRY(SetConsoleMode)
        LEGACY_ENTRY(WriteFile)
        LEGACY_ENTRY(LoadLibraryExW)
        if (result == NULL) {
            LEGACY_ENTRY(WaitOnAddress)
            LEGACY_ENTRY(WakeByAddressSingle)
            LEGACY_ENTRY(CopyContext)
            LEGACY_ENTRY(InitializeContext)
            LEGACY_ENTRY(GetEnabledXStateFeatures)
            LEGACY_ENTRY(SetXStateFeaturesMask)
            LEGACY_ENTRY(LocateXStateFeature)
        }
    } else if (result == NULL && module == GetModuleHandleW(L"advapi32.dll")) {
        LEGACY_ENTRY(EventSetInformation)
    }
#undef LEGACY_ENTRY
    SetLastError(error);
    return result;
}

HMODULE WINAPI CoreCLRLegacyLoadLibrary(const WCHAR *name)
{
    if (lstrcmpiW(name, L"api-ms-win-core-synch-l1-2-0.dll") == 0) {
        // Windows 7 has no address-wait API set. Resolve its optional exports
        // through kernel32 and the scoped compatibility resolver above.
        WCHAR path[MAX_PATH];
        DWORD length = GetModuleFileNameW(GetModuleHandleW(L"kernel32.dll"), path, MAX_PATH);
        return length != 0 && length < MAX_PATH ? LoadLibraryW(path) : NULL;
    }
    if (lstrcmpiW(name, L"ucrtbase.dll") != 0) {
        return NULL;
    }

    // UCRT deployment is independent of the DLL-search update on Windows 7.
    // Only after normal loading fails, use the adjacent allocation-only facade.
    MEMORY_BASIC_INFORMATION info;
    WCHAR path[MAX_PATH];
    if (VirtualQuery((void *)&CoreCLRLegacyLoadLibrary, &info, sizeof(info)) != sizeof(info)) {
        return NULL;
    }
    DWORD length = GetModuleFileNameW((HMODULE)info.AllocationBase, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return NULL;
    }
    while (length != 0 && path[length - 1] != L'\\') {
        --length;
    }
    static const WCHAR facade[] = L"winnt6_ucrt.dll";
    if (length == 0 || length + sizeof(facade) / sizeof(WCHAR) > MAX_PATH) {
        return NULL;
    }
    memcpy(path + length, facade, sizeof(facade));
    return LoadLibraryW(path);
}
