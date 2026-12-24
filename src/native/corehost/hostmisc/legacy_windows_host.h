// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#ifndef LEGACY_WINDOWS_HOST_H
#define LEGACY_WINDOWS_HOST_H

#include "pal.h"

#ifdef __cplusplus
namespace legacy_windows_host
{
    bool monitor_parent(const pal::char_t* value);
    int bootstrap(const pal::string_t& host_path, int argc, const pal::char_t* argv[]);
    bool prepare_runtime(const pal::string_t& runtime_dir, int* exit_code);
    bool runtime_was_relaunched();
}
extern "C" {
#endif // __cplusplus

bool legacy_windows_host_requires_startup_tls(void);

int legacy_windows_apphost_start(int argc, const pal_char_t* argv[],
    const pal_char_t* host_path, const pal_char_t* dotnet_root,
    const pal_char_t* app_path, const pal_char_t* fxr_path, int64_t bundle_offset);

#ifdef __cplusplus
}
#endif // __cplusplus

#endif // LEGACY_WINDOWS_HOST_H
