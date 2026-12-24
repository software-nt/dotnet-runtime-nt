// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "WinLegacyAnsi.inc"

THUNK(BOOL, GetFileAttributesExA, 12, (const char *name, GET_FILEEX_INFO_LEVELS level, void *output))
{
    typedef BOOL (WINAPI *native_fn)(const char *, GET_FILEEX_INFO_LEVELS, void *);
    native_fn native = (native_fn)kernel_proc("GetFileAttributesExA");
    if (native != NULL) {
        return native(name, level, output);
    }
    if (level != GetFileExInfoStandard || output == NULL || name == NULL) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    // FindFirstFileA rejects trailing separators. Keep their directory-only
    // meaning rather than accepting a regular file after removing the suffix.
    size_t length = strlen(name);
    BOOL directory_only = length != 0 && (name[length - 1] == '\\' || name[length - 1] == '/');
    char normalized[MAX_PATH];
    if (directory_only) {
        DWORD count = GetFullPathNameA(name, sizeof(normalized), normalized, NULL);
        if (count == 0) {
            return FALSE;
        }
        if (count >= sizeof(normalized)) {
            SetLastError(ERROR_FILENAME_EXCED_RANGE);
            return FALSE;
        }
        while (count > 3 && (normalized[count - 1] == '\\' || normalized[count - 1] == '/')) {
            --count;
        }
        normalized[count] = '\0';
        name = normalized;
    }

    /* FindFirstFileA rejects a drive root on Windows 95. FAT roots have
       no directory entry from which to read file sizes or timestamps. */
    if (name != NULL && name[0] != '\0' && name[1] == ':' &&
        (name[2] == '\\' || name[2] == '/') && name[3] == '\0') {
        DWORD attributes = GetFileAttributesA(name);
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            return FALSE;
        }
        WIN32_FILE_ATTRIBUTE_DATA *data = output;
        memset(data, 0, sizeof(*data));
        data->dwFileAttributes = attributes;
        return TRUE;
    }

    WIN32_FIND_DATAA data;
    HANDLE file = FindFirstFileA(name, &data);
    if (file == INVALID_HANDLE_VALUE) {
        return FALSE;
    }
    FindClose(file);
    if (directory_only && (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return FALSE;
    }

    WIN32_FILE_ATTRIBUTE_DATA *attributes = output;
    attributes->dwFileAttributes = data.dwFileAttributes;
    attributes->ftCreationTime = data.ftCreationTime;
    attributes->ftLastAccessTime = data.ftLastAccessTime;
    attributes->ftLastWriteTime = data.ftLastWriteTime;
    attributes->nFileSizeHigh = data.nFileSizeHigh;
    attributes->nFileSizeLow = data.nFileSizeLow;
    return TRUE;
}

THUNK(BOOL, IsDebuggerPresent, 0, (void))
{
    return FALSE;
}

THUNK(BOOL, IsProcessorFeaturePresent, 4, (DWORD feature))
{
    typedef BOOL (WINAPI *processor_feature_fn)(DWORD);
    processor_feature_fn native = (processor_feature_fn)kernel_proc("IsProcessorFeaturePresent");
    return native != NULL && native(feature);
}

THUNK(BOOL, SetThreadPriorityBoost, 8, (HANDLE thread, BOOL disable))
{
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

THUNK(BOOL, SwitchToThread, 0, (void))
{
    Sleep(0);
    return FALSE;
}

THUNK(HRESULT, CoInitializeEx, 8, (void *reserved, DWORD flags))
{
    typedef HRESULT (WINAPI *initialize_com_fn)(void *, DWORD);
    HMODULE ole32 = GetModuleHandleA("OLE32.DLL");
    initialize_com_fn native = (initialize_com_fn)GetProcAddress(ole32, "CoInitializeEx");
    if (native != NULL) {
        return native(reserved, flags);
    }

    /* Windows 95 installations without CoInitializeEx only expose STA initialization. */
    if (flags != COINIT_APARTMENTTHREADED) {
        return E_NOTIMPL;
    }
    return CoInitialize(reserved);
}
