// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "pal.h"
#include "hostfxr.h"
#include "error_codes.h"
#include "trace.h"
#include "utils.h"
#include "legacy_windows_host.h"

int __cdecl wmain(int argc, const pal::char_t* argv[])
{
    if (argc < 3 || pal::strcmp(argv[1], L"--legacy-parent-handle") != 0 ||
        !legacy_windows_host::monitor_parent(argv[2]))
    {
        return StatusCode::InvalidArgFailure;
    }
    argc -= 2;
    argv += 2;
    trace::setup();
    pal::string_t executable;
    if (!pal::get_own_executable_path(&executable))
    {
        return StatusCode::CurrentHostFindFailure;
    }
#ifdef LEGACY_RUNTIME_WORKER
    const pal::char_t* expected_name = L"dotnet-runtime.exe";
    if (argc < 5 || pal::strcmp(argv[1], L"--legacy-working-directory") != 0 || !SetCurrentDirectoryW(argv[2]))
    {
        trace::error(_X("Invalid legacy runtime worker working directory."));
        return StatusCode::InvalidArgFailure;
    }
    argc -= 2;
    argv += 2;
#else
    const pal::char_t* expected_name = L"dotnet-fxr.exe";
#endif // LEGACY_RUNTIME_WORKER
    if (pal::strcasecmp(get_filename(executable).c_str(), expected_name) != 0)
    {
        return StatusCode::InvalidArgFailure;
    }

    pal::string_t root;
    pal::string_t app;
    pal::string_t host;
    int64_t bundle_offset = 0;
    int argument_offset;
    bool apphost = argc >= 6 && pal::strcmp(argv[1], L"--legacy-apphost") == 0;
    if (apphost)
    {
        root = argv[2];
        app = argv[3];
        host = argv[5];
        argument_offset = 5;
        const pal::char_t* digit = argv[4];
        if (*digit == L'\0')
        {
            return StatusCode::InvalidArgFailure;
        }
        for (; *digit != L'\0'; ++digit)
        {
            if (*digit < L'0' || *digit > L'9' || bundle_offset > (INT64_MAX - (*digit - L'0')) / 10)
            {
                return StatusCode::InvalidArgFailure;
            }
            bundle_offset = bundle_offset * 10 + (*digit - L'0');
        }
        if ((!root.empty() && !pal::is_path_fully_qualified(root)) || !pal::is_path_fully_qualified(app))
        {
            return StatusCode::InvalidArgFailure;
        }
    }
    else if (argc >= 3 && pal::strcmp(argv[1], L"--legacy-dotnet") == 0 &&
        pal::strcasecmp(get_filename(argv[2]).c_str(), L"dotnet.exe") == 0)
    {
        host = argv[2];
        root = get_directory(host);
        app = root;
        append_path(&app, L"dotnet.dll");
        argument_offset = 2;
    }
    else
    {
        trace::error(_X("Invalid legacy dotnet worker invocation."));
        return StatusCode::InvalidArgFailure;
    }
    if (!pal::is_path_fully_qualified(host))
    {
        return StatusCode::InvalidArgFailure;
    }

    pal::string_t muxer;
    if (apphost)
    {
        // Apphosts may be self-contained. Preserve an inherited muxer contract;
        // otherwise publish it only when this runtime root has a real dotnet.
        if (!pal::getenv(L"DOTNET_HOST_PATH", &muxer) && !root.empty())
        {
            muxer = root;
            append_path(&muxer, L"dotnet.exe");
            if (!pal::file_exists(muxer))
            {
                muxer.clear();
            }
        }
    }
    else
    {
        muxer = host;
    }
    if (!muxer.empty() && !SetEnvironmentVariableW(L"DOTNET_HOST_PATH", muxer.c_str()))
    {
        return StatusCode::CoreHostEntryPointFailure;
    }
#ifdef LEGACY_RUNTIME_WORKER
    pal::string_t launcher;
    if (pal::getenv(L"DOTNET_LEGACY_HOST_LAUNCHER_PID", &launcher))
    {
        pal::string_t identity = launcher + L":" + std::to_wstring(GetCurrentProcessId());
        if (!SetEnvironmentVariableW(L"DOTNET_LEGACY_HOST_PROCESS_ID", identity.c_str()) ||
            !SetEnvironmentVariableW(L"DOTNET_LEGACY_HOST_LAUNCHER_PID", nullptr))
        {
            return StatusCode::CoreHostEntryPointFailure;
        }
    }
    else
    {
        // Do not propagate an inherited identity into an unrelated process.
        SetEnvironmentVariableW(L"DOTNET_LEGACY_HOST_PROCESS_ID", nullptr);
    }
#endif // LEGACY_RUNTIME_WORKER
    // The import is forced by the linker. Resolving its entry point from the
    // resident module does not dynamically load a second TLS-bearing DLL.
    auto main = reinterpret_cast<hostfxr_main_startupinfo_fn>(
        GetProcAddress(GetModuleHandleW(L"hostfxr.dll"), "hostfxr_main_startupinfo"));
    if (main == nullptr)
    {
        return StatusCode::CoreHostEntryPointFailure;
    }
    int result;
    if (bundle_offset != 0)
    {
        auto bundle_main = reinterpret_cast<hostfxr_main_bundle_startupinfo_fn>(
            GetProcAddress(GetModuleHandleW(L"hostfxr.dll"), "hostfxr_main_bundle_startupinfo"));
        if (bundle_main == nullptr)
        {
            return StatusCode::CoreHostEntryPointFailure;
        }
        result = bundle_main(argc - argument_offset, argv + argument_offset,
            host.c_str(), root.c_str(), app.c_str(), bundle_offset);
    }
    else
    {
        result = main(argc - argument_offset, argv + argument_offset, host.c_str(), root.c_str(), app.c_str());
    }
    trace::flush();
    return result;
}
