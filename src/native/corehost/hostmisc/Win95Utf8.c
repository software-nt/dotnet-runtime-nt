// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include <windows.h>
#include <string.h>
#include <wchar.h>

extern int __cdecl Win95HostIsWin9x(void);

// Stock Win95 rejects CP_UTF8, while Win98 encodes surrogate pairs as CESU-8.
// Reuse the host's existing UTF converter for this code page on both 9x systems.
// Other code pages and NT hosts retain their native conversion contracts.
#include <limits.h>
#include <minipal/utf8.h>

int WINAPI legacy_windows_utf8_WideCharToMultiByte(UINT page, DWORD flags, const WCHAR *input, int input_count,
    char *output, int output_capacity, const char *default_char, BOOL *used_default)
{
    if (page != CP_UTF8 || !Win95HostIsWin9x()) {
        typedef int (WINAPI *native_fn)(UINT, DWORD, const WCHAR *, int, char *, int, const char *, BOOL *);
        return ((native_fn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "WideCharToMultiByte"))(
            page, flags, input, input_count, output, output_capacity, default_char, used_default);
    }
    if (flags != 0) {
        SetLastError(ERROR_INVALID_FLAGS);
        return 0;
    }
    if (input == NULL || input_count == 0 || input_count < -1 || output_capacity < 0 ||
        (output_capacity != 0 && output == NULL) || default_char != NULL || used_default != NULL ||
        (const void *)input == (const void *)output) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    size_t count = input_count == -1 ? wcslen(input) + 1 : (size_t)input_count;
    size_t required = minipal_get_length_utf16_to_utf8((const CHAR16_T *)input, count, 0);
    if (required > INT_MAX || (output_capacity != 0 && required > (size_t)output_capacity)) {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    if (output_capacity == 0) {
        return (int)required;
    }
    size_t written = minipal_convert_utf16_to_utf8((const CHAR16_T *)input, count, output, output_capacity, 0);
    if (written == 0) {
        SetLastError(ERROR_NO_UNICODE_TRANSLATION);
    }
    return (int)written;
}

int WINAPI legacy_windows_utf8_MultiByteToWideChar(UINT page, DWORD flags, const char *input, int input_count,
    WCHAR *output, int output_capacity)
{
    if (page != CP_UTF8 || !Win95HostIsWin9x()) {
        typedef int (WINAPI *native_fn)(UINT, DWORD, const char *, int, WCHAR *, int);
        return ((native_fn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "MultiByteToWideChar"))(
            page, flags, input, input_count, output, output_capacity);
    }
    if ((flags & ~MB_ERR_INVALID_CHARS) != 0) {
        SetLastError(ERROR_INVALID_FLAGS);
        return 0;
    }
    if (input == NULL || input_count == 0 || input_count < -1 || output_capacity < 0 ||
        (output_capacity != 0 && output == NULL) || (const void *)input == (const void *)output) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    size_t count = input_count == -1 ? strlen(input) + 1 : (size_t)input_count;
    unsigned conversion_flags = flags & MB_ERR_INVALID_CHARS ? MINIPAL_MB_NO_REPLACE_INVALID_CHARS : 0;
    size_t required = minipal_get_length_utf8_to_utf16(input, count, conversion_flags);
    if (required == 0) {
        SetLastError(ERROR_NO_UNICODE_TRANSLATION);
        return 0;
    }
    if (required > INT_MAX || (output_capacity != 0 && required > (size_t)output_capacity)) {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    if (output_capacity == 0) {
        return (int)required;
    }
    size_t written = minipal_convert_utf8_to_utf16(input, count, (CHAR16_T *)output, output_capacity, conversion_flags);
    if (written == 0) {
        SetLastError(ERROR_NO_UNICODE_TRANSLATION);
    }
    return (int)written;
}
