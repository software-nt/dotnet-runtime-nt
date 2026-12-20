// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// This CRT-free DLL registers native SEH frames. Publish the linker's SafeSEH
// table so current Windows can validate them too. Win9x ignores this directory.
extern void *__safe_se_handler_table[];
extern BYTE __safe_se_handler_count;
const struct {
    DWORD prefix[16];
    DWORD handlers;
    DWORD count;
} _load_config_used = {
    { 72 }, (DWORD)__safe_se_handler_table, (DWORD)&__safe_se_handler_count
};
