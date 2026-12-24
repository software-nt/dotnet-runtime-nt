// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// Reuse the qualified Win95 runtime fallbacks for the native hosts and static CRT.
#include "../../../coreclr/minipal/Windows/Win95Compat.c"

int __cdecl Win95HostIsWin9x(void)
{
    return is_win9x();
}

THUNK(BOOLEAN, TryAcquireSRWLockExclusive, 4, (SRWLOCK *lock))
{
    typedef BOOLEAN (WINAPI *native_fn)(SRWLOCK *);
    native_fn native = (native_fn)legacy_kernel_proc("TryAcquireSRWLockExclusive");
    if (native != NULL) {
        return native(lock);
    }
    return InterlockedCompareExchange((volatile LONG *)&lock->Ptr, 1, 0) == 0;
}

THUNK(void, GetSystemTimePreciseAsFileTime, 4, (FILETIME *time))
{
    typedef void (WINAPI *native_fn)(FILETIME *);
    native_fn native = (native_fn)legacy_kernel_proc("GetSystemTimePreciseAsFileTime");
    if (native != NULL) {
        native(time);
        return;
    }
    GetSystemTimeAsFileTime(time);
}

THUNK(BOOL, InitOnceBeginInitialize, 16, (INIT_ONCE *once, DWORD flags, BOOL *pending, void **context))
{
    typedef BOOL (WINAPI *native_fn)(INIT_ONCE *, DWORD, BOOL *, void **);
    native_fn native = (native_fn)legacy_kernel_proc("InitOnceBeginInitialize");
    if (native != NULL) {
        return native(once, flags, pending, context);
    }
    if (pending == NULL || (flags & ~INIT_ONCE_CHECK_ONLY) != 0) {
        // The host/CRT use synchronous initialization. Async initialization is
        // not supplied by this scoped adapter on legacy Windows.
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    for (;;) {
        LONG state = InterlockedCompareExchange((volatile LONG *)&once->Ptr, 0, 0);
        if ((state & 3) == 2) {
            *pending = FALSE;
            if (context != NULL) {
                *context = (void *)(ULONG_PTR)(state & ~3);
            }
            return TRUE;
        }
        if (flags & INIT_ONCE_CHECK_ONLY) {
            SetLastError(ERROR_GEN_FAILURE);
            return FALSE;
        }
        if (state == 0 && InterlockedCompareExchange((volatile LONG *)&once->Ptr, 1, 0) == 0) {
            *pending = TRUE;
            if (context != NULL) {
                *context = NULL;
            }
            return TRUE;
        }
        Sleep(1);
    }
}

THUNK(BOOL, InitOnceComplete, 12, (INIT_ONCE *once, DWORD flags, void *context))
{
    typedef BOOL (WINAPI *native_fn)(INIT_ONCE *, DWORD, void *);
    native_fn native = (native_fn)legacy_kernel_proc("InitOnceComplete");
    if (native != NULL) {
        return native(once, flags, context);
    }
    if ((flags & ~INIT_ONCE_INIT_FAILED) != 0 || ((ULONG_PTR)context & 3) != 0 ||
        ((flags & INIT_ONCE_INIT_FAILED) != 0 && context != NULL)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    LONG state = flags & INIT_ONCE_INIT_FAILED ? 0 : (LONG)((ULONG_PTR)context | 2);
    if (InterlockedCompareExchange((volatile LONG *)&once->Ptr, state, 1) != 1) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    return TRUE;
}

THUNK(LSTATUS, RegGetValueW, 28, (HKEY key, const WCHAR *subkey, const WCHAR *value, DWORD flags,
    DWORD *type, void *data, DWORD *size))
{
    typedef LSTATUS (WINAPI *native_fn)(HKEY, const WCHAR *, const WCHAR *, DWORD, DWORD *, void *, DWORD *);
    native_fn native = (native_fn)GetProcAddress(GetModuleHandleW(L"advapi32.dll"), "RegGetValueW");
    if (native != NULL) {
        return native(key, subkey, value, flags, type, data, size);
    }
    // Only the host's existing-key, non-expanding REG_SZ queries are supplied.
    // Reject other contracts rather than interpreting their flags differently.
    if (size == NULL || flags != RRF_RT_REG_SZ || (subkey != NULL && subkey[0] != 0)) {
        return ERROR_INVALID_PARAMETER;
    }
    DWORD actual_type;
    DWORD bytes = 0;
    LSTATUS status = RegQueryValueExW(key, value, NULL, &actual_type, NULL, &bytes);
    if (status != ERROR_SUCCESS) {
        return status;
    }
    if (actual_type != REG_SZ) {
        return ERROR_UNSUPPORTED_TYPE;
    }
    if (type != NULL) {
        *type = actual_type;
    }
    if (data == NULL) {
        // RegGetValue's string size query reserves terminator space. Native
        // Windows may return padding beyond the actual bytes later copied.
        if (bytes > MAXDWORD - 2 * sizeof(WCHAR)) {
            return ERROR_NOT_ENOUGH_MEMORY;
        }
        *size = bytes + 2 * sizeof(WCHAR);
        return ERROR_SUCCESS;
    }
    if (*size < bytes) {
        *size = bytes;
        return ERROR_MORE_DATA;
    }
    if (bytes > MAXDWORD - sizeof(WCHAR)) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    DWORD capacity = bytes + sizeof(WCHAR);
    WCHAR *buffer = HeapAlloc(GetProcessHeap(), 0, capacity);
    if (buffer == NULL) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    bytes = capacity;
    status = RegQueryValueExW(key, value, NULL, &actual_type, (BYTE *)buffer, &bytes);
    if (status == ERROR_SUCCESS) {
        if (actual_type != REG_SZ) {
            status = ERROR_UNSUPPORTED_TYPE;
        } else if (bytes % sizeof(WCHAR) != 0) {
            status = ERROR_INVALID_DATA;
        } else {
            if (bytes == 0 || buffer[bytes / sizeof(WCHAR) - 1] != 0) {
                if (bytes > capacity - sizeof(WCHAR)) {
                    status = ERROR_MORE_DATA;
                    *size = bytes <= MAXDWORD - sizeof(WCHAR) ? bytes + sizeof(WCHAR) : MAXDWORD;
                } else {
                    buffer[bytes / sizeof(WCHAR)] = 0;
                    bytes += sizeof(WCHAR);
                }
            }
            if (status == ERROR_SUCCESS) {
                if (data != NULL) {
                    if (*size < bytes) {
                        status = ERROR_MORE_DATA;
                    } else {
                        memcpy(data, buffer, bytes);
                    }
                }
                *size = bytes;
                if (type != NULL) {
                    *type = actual_type;
                }
            }
        }
    }
    HeapFree(GetProcessHeap(), 0, buffer);
    return status;
}

THUNK(DWORD, GetFinalPathNameByHandleW, 16, (HANDLE file, wchar_t *path, DWORD capacity, DWORD flags))
{
    typedef DWORD (WINAPI *native_fn)(HANDLE, wchar_t *, DWORD, DWORD);
    native_fn native = (native_fn)kernel_proc("GetFinalPathNameByHandleW");
    if (native != NULL) {
        return native(file, path, capacity, flags);
    }
    // Win9x has no NT reparse points or final-path-by-handle API. The host's
    // realpath already falls back to its existence-checked fullpath operation.
    // Do not invent a filename for an arbitrary handle or modify the NT profile.
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return 0;
}
