// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef COREHOST_WIN95_UTF8_H
#define COREHOST_WIN95_UTF8_H

#ifdef __cplusplus
extern "C" {
#endif

int WINAPI legacy_windows_utf8_WideCharToMultiByte(UINT page, DWORD flags, const WCHAR *input, int input_count,
    char *output, int output_capacity, const char *default_char, BOOL *used_default);
int WINAPI legacy_windows_utf8_MultiByteToWideChar(UINT page, DWORD flags, const char *input, int input_count,
    WCHAR *output, int output_capacity);

#ifdef __cplusplus
}
#endif

// Keep these adapters local to the selected host PAL; shared runtime and Native
// AOT adapters retain their own code-page behavior.
#define WideCharToMultiByte legacy_windows_utf8_WideCharToMultiByte
#define MultiByteToWideChar legacy_windows_utf8_MultiByteToWideChar

#endif // COREHOST_WIN95_UTF8_H
