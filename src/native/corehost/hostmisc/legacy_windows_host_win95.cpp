// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "legacy_windows_host.h"
#include "error_codes.h"
#include "fxr_resolver.h"
#include "trace.h"
#include "utils.h"

extern "C" int __cdecl Win95HostIsWin9x(void);

namespace
{
    bool g_runtime_relaunched = false;

    // CreateProcess uses CRT argument rules, including trailing backslashes and
    // embedded quotes. Always quote each argument, including an empty string.
    void append_argument(pal::string_t& command, const pal::char_t* argument)
    {
        if (!command.empty())
        {
            command.push_back(L' ');
        }
        command.push_back(L'"');
        size_t slashes = 0;
        for (const pal::char_t* p = argument; *p != L'\0'; ++p)
        {
            if (*p == L'\\')
            {
                ++slashes;
                continue;
            }
            command.append(*p == L'"' ? slashes * 2 + 1 : slashes, L'\\');
            slashes = 0;
            command.push_back(*p);
        }
        command.append(slashes * 2, L'\\');
        command.push_back(L'"');
    }

    BOOL WINAPI wait_for_child_control(DWORD control)
    {
        // Console signals reach the worker as well. Keep the parent alive until
        // its managed child finishes handling Ctrl+C or Ctrl+Break.
        return control == CTRL_C_EVENT || control == CTRL_BREAK_EVENT;
    }

    bool set_launcher_process_id()
    {
        // A TLS worker has its own PID. Publish the launcher PID for consumers
        // whose private IPC endpoint must match the process they started.
        auto value = std::to_wstring(GetCurrentProcessId());
        return SetEnvironmentVariableW(L"DOTNET_LEGACY_HOST_LAUNCHER_PID", value.c_str()) != FALSE;
    }

    DWORD WINAPI terminate_on_parent_exit(void* state)
    {
        HANDLE parent = static_cast<HANDLE>(state);
        DWORD code = StatusCode::CoreHostEntryPointFailure;
        if (WaitForSingleObject(parent, INFINITE) == WAIT_OBJECT_0)
        {
            GetExitCodeProcess(parent, &code);
        }
        CloseHandle(parent);
        // A TLS worker is an implementation detail of its launcher, not an
        // independent application. Abrupt parent termination must close its
        // redirected handles and terminate the rest of the worker chain.
        TerminateProcess(GetCurrentProcess(), code);
        return code;
    }

    int launch(const pal::string_t& executable, pal::string_t command, const pal::char_t* cwd)
    {
        trace::info(_X("Starting legacy host worker [%s], startup directory [%s]"), executable.c_str(), cwd == nullptr ? L"" : cwd);
        trace::flush();
        HANDLE parent = nullptr;
        if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &parent,
            SYNCHRONIZE | PROCESS_QUERY_INFORMATION, TRUE, 0))
        {
            trace::error(_X("Failed to create legacy host parent handle, error %u."), GetLastError());
            return StatusCode::CoreHostEntryPointFailure;
        }
        pal::string_t child_command;
        append_argument(child_command, executable.c_str());
        append_argument(child_command, L"--legacy-parent-handle");
        append_argument(child_command, std::to_wstring(reinterpret_cast<uintptr_t>(parent)).c_str());
        child_command.append(L" ");
        child_command.append(command);
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        HANDLE* destinations[] = { &startup.hStdInput, &startup.hStdOutput, &startup.hStdError };
        DWORD identifiers[] = { STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE };
        bool handles_valid = true;
        for (size_t i = 0; i < 3; ++i)
        {
            HANDLE original = GetStdHandle(identifiers[i]);
            if (original != nullptr && original != INVALID_HANDLE_VALUE &&
                !DuplicateHandle(GetCurrentProcess(), original, GetCurrentProcess(), destinations[i], 0, TRUE, DUPLICATE_SAME_ACCESS))
            {
                // GetStdHandle may retain a closed handle after a redirected
                // launch. Keep that stream absent, just as for a null handle.
                if (GetLastError() == ERROR_INVALID_HANDLE)
                {
                    *destinations[i] = nullptr;
                    continue;
                }
                handles_valid = false;
                break;
            }
        }

        PROCESS_INFORMATION process{};
        BOOL created = handles_valid && CreateProcessW(executable.c_str(), child_command.data(), nullptr, nullptr,
            TRUE, 0, nullptr, cwd, &startup, &process);
        DWORD error = created ? ERROR_SUCCESS : GetLastError();
        CloseHandle(parent);
        for (HANDLE* handle : destinations)
        {
            if (*handle != nullptr)
            {
                CloseHandle(*handle);
            }
        }
        if (!created)
        {
            trace::error(_X("Failed to start legacy host worker [%s], error %u."), executable.c_str(), error);
            return StatusCode::CoreHostLibLoadFailure;
        }

        CloseHandle(process.hThread);
        BOOL handler_added = SetConsoleCtrlHandler(wait_for_child_control, TRUE);
        DWORD result = StatusCode::CoreHostLibLoadFailure;
        if (WaitForSingleObject(process.hProcess, INFINITE) != WAIT_OBJECT_0 || !GetExitCodeProcess(process.hProcess, &result))
        {
            trace::error(_X("Failed to wait for legacy host worker, error %u."), GetLastError());
            result = StatusCode::CoreHostLibLoadFailure;
        }
        if (handler_added)
        {
            SetConsoleCtrlHandler(wait_for_child_control, FALSE);
        }
        CloseHandle(process.hProcess);
        return static_cast<int>(result);
    }
}

bool legacy_windows_host::monitor_parent(const pal::char_t* value)
{
    uintptr_t number = 0;
    if (*value == L'\0')
    {
        return false;
    }
    for (; *value != L'\0'; ++value)
    {
        if (*value < L'0' || *value > L'9' || number > (UINTPTR_MAX - (*value - L'0')) / 10)
        {
            return false;
        }
        number = number * 10 + (*value - L'0');
    }
    if (number == 0 || number == UINTPTR_MAX)
    {
        return false;
    }
    HANDLE parent = reinterpret_cast<HANDLE>(number);
    DWORD wait = WaitForSingleObject(parent, 0);
    if (Win95HostIsWin9x())
    {
        // Win9x has no process-handle-to-PID query or usable handle-flag setter.
        // GetPriorityClass rejects non-process handles on both 95 OSR2.1 and 98 SE.
        // Keep the inherited process object stable, then give only this worker a
        // non-inheritable duplicate instead of propagating it to managed children.
        DWORD exit_code;
        HANDLE private_parent = nullptr;
        if (GetPriorityClass(parent) == 0 || !GetExitCodeProcess(parent, &exit_code) ||
            (wait != WAIT_OBJECT_0 && wait != WAIT_TIMEOUT) ||
            !DuplicateHandle(GetCurrentProcess(), parent, GetCurrentProcess(), &private_parent,
                SYNCHRONIZE | PROCESS_QUERY_INFORMATION, FALSE, 0))
        {
            CloseHandle(parent);
            return false;
        }
        CloseHandle(parent);
        parent = private_parent;
    }
    else
    {
        DWORD flags;
        DWORD parent_id = GetProcessId(parent);
        if (parent_id == 0 || parent_id == GetCurrentProcessId() ||
            (wait != WAIT_OBJECT_0 && wait != WAIT_TIMEOUT) ||
            !GetHandleInformation(parent, &flags) || (flags & HANDLE_FLAG_INHERIT) == 0 ||
            !SetHandleInformation(parent, HANDLE_FLAG_INHERIT, 0))
        {
            CloseHandle(parent);
            return false;
        }
    }
    // Stop this handle propagating into managed children. Each worker watches
    // its immediate parent through a new read-only process handle instead.
    DWORD thread_id;
    HANDLE thread = CreateThread(nullptr, 0, terminate_on_parent_exit, parent, 0, &thread_id);
    if (thread == nullptr)
    {
        CloseHandle(parent);
        return false;
    }
    CloseHandle(thread);
    return true;
}

int legacy_windows_host::bootstrap(const pal::string_t& host_path, int argc, const pal::char_t* argv[])
{
    pal::string_t fxr_path = get_directory(host_path);
    append_path(&fxr_path, LIBFXR_NAME);
    if (!pal::file_exists(fxr_path))
    {
        pal_char_t* root = nullptr;
        pal_char_t* resolved = nullptr;
        bool found = fxr_resolver_try_get_path(host_path.c_str(), fxr_search_location_default, nullptr, &root, &resolved);
        if (found)
        {
            fxr_path.assign(resolved);
        }
        free(root);
        free(resolved);
        if (!found)
        {
            return StatusCode::CoreHostLibMissingFailure;
        }
    }

    pal::string_t worker = get_directory(fxr_path);
    append_path(&worker, L"dotnet-fxr.exe");
    pal::string_t command;
    append_argument(command, L"--legacy-dotnet");
    append_argument(command, host_path.c_str());
    for (int i = 1; i < argc; ++i)
    {
        append_argument(command, argv[i]);
    }
    if (!set_launcher_process_id())
    {
        return StatusCode::CoreHostEntryPointFailure;
    }
    return launch(worker, std::move(command), nullptr);
}

extern "C" bool legacy_windows_host_requires_startup_tls(void)
{
    // Vista added loader support for dynamically loaded static TLS. Unknown
    // kernels retain the conservative startup-worker contract.
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    using get_version_fn = LONG (WINAPI*)(OSVERSIONINFOW*);
    auto get_version = ntdll == nullptr ? nullptr : reinterpret_cast<get_version_fn>(GetProcAddress(ntdll, "RtlGetVersion"));
    OSVERSIONINFOW version = { sizeof(OSVERSIONINFOW) };
    return get_version == nullptr || get_version(&version) != 0 || version.dwMajorVersion < 6;
}

bool legacy_windows_host::prepare_runtime(const pal::string_t& runtime_dir, int* exit_code)
{
    if (!legacy_windows_host_requires_startup_tls())
    {
        return false;
    }

    const pal::char_t* libraries[] = { LIBHOSTPOLICY_NAME, L"coreclr.dll", L"clrjit.dll" };
    bool any_loaded = false;
    bool all_match = true;
    for (const pal::char_t* library : libraries)
    {
        HMODULE module = GetModuleHandleW(library);
        pal::string_t actual;
        pal::string_t expected = runtime_dir;
        append_path(&expected, library);
        any_loaded |= module != nullptr;
        all_match &= module != nullptr && pal::get_module_path(module, &actual) &&
            pal::are_paths_equal_with_normalized_casing(actual, expected);
    }
    if (all_match)
    {
        return false;
    }

    *exit_code = StatusCode::CoreHostLibLoadFailure;
    pal::string_t executable;
    if (any_loaded || !pal::get_own_executable_path(&executable) ||
        pal::strcasecmp(get_filename(executable).c_str(), L"dotnet-fxr.exe") != 0)
    {
        // Never combine different runtime versions, loop on a failed startup
        // import, or silently change the process model of embedding hosts.
        trace::error(_X("The legacy host requires startup imports of hostpolicy, CoreCLR and JIT from [%s]."), runtime_dir.c_str());
        return true;
    }

    pal::string_t cwd;
    if (!pal::getcwd(&cwd))
    {
        trace::error(_X("Failed to preserve the application working directory."));
        return true;
    }
    pal::string_t worker = get_directory(executable);
    append_path(&worker, L"dotnet-runtime.exe");
    pal::string_t command;
    append_argument(command, L"--legacy-working-directory");
    append_argument(command, cwd.c_str());

    // Replay the original muxer command, excluding the current worker's
    // executable and parent-handle prefix. These three tokens contain no
    // embedded quotes or escaped quotes; argv[0] has the special CRT rules.
    const pal::char_t* tail = GetCommandLineW();
    for (int i = 0; i < 3; ++i)
    {
        while (*tail == L' ' || *tail == L'\t')
        {
            ++tail;
        }
        bool quoted = false;
        while (*tail != L'\0')
        {
            if (*tail == L'"')
            {
                quoted = !quoted;
            }
            else if (!quoted && (*tail == L' ' || *tail == L'\t'))
            {
                break;
            }
            ++tail;
        }
    }
    command.append(tail);
    // Pre-Vista loaders cannot establish static TLS with LoadLibrary. The
    // selected runtime is the child's startup directory only; the worker
    // restores the caller's cwd before SDK/global.json resolution is repeated.
    g_runtime_relaunched = true;
    *exit_code = launch(worker, std::move(command), runtime_dir.c_str());
    return true;
}

bool legacy_windows_host::runtime_was_relaunched()
{
    return g_runtime_relaunched;
}

int legacy_windows_apphost_start(int argc, const pal_char_t* argv[],
    const pal_char_t* host_path, const pal_char_t* dotnet_root,
    const pal_char_t* app_path, const pal_char_t* fxr_path, int64_t bundle_offset)
{
    pal::string_t root = dotnet_root == nullptr ? L"" : dotnet_root;
    pal::string_t fxr = fxr_path;
    if ((!root.empty() && !pal::fullpath(&root)) || !pal::fullpath(&fxr))
    {
        return StatusCode::CoreHostLibMissingFailure;
    }
    pal::string_t worker = get_directory(fxr);
    append_path(&worker, L"dotnet-fxr.exe");
    pal::string_t command;
    append_argument(command, L"--legacy-apphost");
    append_argument(command, root.c_str());
    append_argument(command, app_path);
    append_argument(command, std::to_wstring(bundle_offset).c_str());
    append_argument(command, host_path);
    for (int i = 1; i < argc; ++i)
    {
        append_argument(command, argv[i]);
    }
    if (!set_launcher_process_id())
    {
        return StatusCode::CoreHostEntryPointFailure;
    }
    return launch(worker, std::move(command), nullptr);
}
