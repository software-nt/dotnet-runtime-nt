// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// Share the established API fallbacks, but provide a complete x86 context for
// CoreCLR. The AOT capture implementation intentionally only supplies CS/SS.
#define WINNT4_FULL_CAPTURE_CONTEXT
#define WINNT4_CORECLR
#include "../../nativeaot/BuildIntegration/WinNt4Compat.c"
#include <stddef.h>

_Static_assert(offsetof(CONTEXT, Edi) == 156 && offsetof(CONTEXT, Eip) == 184 &&
    offsetof(CONTEXT, ExtendedRegisters) == 204, "Unexpected x86 CONTEXT layout");

static FARPROC legacy_kernel_proc(const char *name)
{
    return GetProcAddress(GetModuleHandleW(L"kernel32.dll"), name);
}

THUNK(BOOL, CopyContext, 12, (CONTEXT *to, DWORD flags, CONTEXT *from))
{
    typedef BOOL (WINAPI *native_fn)(CONTEXT *, DWORD, CONTEXT *);
    native_fn native = (native_fn)legacy_kernel_proc("CopyContext");
    if (native != NULL) {
        return native(to, flags, from);
    }
    // NT4's OS exception context omits the extended register area. Respect
    // both buffers' advertised state so GC resume cannot overwrite its frame.
    DWORD copied_flags = flags & to->ContextFlags & from->ContextFlags;
    size_t size = (copied_flags & CONTEXT_EXTENDED_REGISTERS) == CONTEXT_EXTENDED_REGISTERS
        ? sizeof(*to) : offsetof(CONTEXT, ExtendedRegisters);
    memcpy(to, from, size);
    to->ContextFlags = copied_flags;
    return TRUE;
}

THUNK(BOOL, InitializeContext, 16, (void *buffer, DWORD flags, CONTEXT **context, DWORD *size))
{
    typedef BOOL (WINAPI *native_fn)(void *, DWORD, CONTEXT **, DWORD *);
    native_fn native = (native_fn)legacy_kernel_proc("InitializeContext");
    if (native != NULL) {
        return native(buffer, flags, context, size);
    }
    if (buffer == NULL || *size < sizeof(CONTEXT)) {
        *size = sizeof(CONTEXT);
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }
    *context = (CONTEXT *)buffer;
    memset(*context, 0, sizeof(**context));
    (*context)->ContextFlags = flags;
    return TRUE;
}

THUNK(DWORD64, GetEnabledXStateFeatures, 0, (void))
{
    typedef DWORD64 (WINAPI *native_fn)(void);
    native_fn native = (native_fn)legacy_kernel_proc("GetEnabledXStateFeatures");
    return native != NULL ? native() : 0;
}

THUNK(BOOL, SetXStateFeaturesMask, 12, (CONTEXT *context, DWORD64 features))
{
    typedef BOOL (WINAPI *native_fn)(CONTEXT *, DWORD64);
    native_fn native = (native_fn)legacy_kernel_proc("SetXStateFeaturesMask");
    if (native != NULL) {
        return native(context, features);
    }
    if (features == 0) {
        return TRUE;
    }
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

THUNK(void *, AddVectoredExceptionHandler, 8, (ULONG first, LPTOP_LEVEL_EXCEPTION_FILTER handler))
{
    typedef void * (WINAPI *native_fn)(ULONG, LPTOP_LEVEL_EXCEPTION_FILTER);
    native_fn native = (native_fn)legacy_kernel_proc("AddVectoredExceptionHandler");
    if (native != NULL) {
        return native(first, handler);
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return NULL;
}

THUNK(void, InitializeSRWLock, 4, (SRWLOCK *lock))
{
    lock->Ptr = NULL;
}

THUNK(void, AcquireSRWLockExclusive, 4, (SRWLOCK *lock))
{
    typedef void (WINAPI *native_fn)(SRWLOCK *);
    native_fn native = (native_fn)legacy_kernel_proc("AcquireSRWLockExclusive");
    if (native != NULL) {
        native(lock);
        return;
    }
    while (InterlockedCompareExchange((volatile LONG *)&lock->Ptr, 1, 0) != 0) {
        Sleep(1);
    }
}

THUNK(void, ReleaseSRWLockExclusive, 4, (SRWLOCK *lock))
{
    typedef void (WINAPI *native_fn)(SRWLOCK *);
    native_fn native = (native_fn)legacy_kernel_proc("ReleaseSRWLockExclusive");
    if (native != NULL) {
        native(lock);
        return;
    }
    InterlockedExchange((volatile LONG *)&lock->Ptr, 0);
}

THUNK(void, AcquireSRWLockShared, 4, (SRWLOCK *lock))
{
    typedef void (WINAPI *native_fn)(SRWLOCK *);
    native_fn native = (native_fn)legacy_kernel_proc("AcquireSRWLockShared");
    if (native != NULL) {
        native(lock);
        return;
    }
    for (;;) {
        LONG value = InterlockedCompareExchange((volatile LONG *)&lock->Ptr, 0, 0);
        if ((value & 1) == 0 && InterlockedCompareExchange((volatile LONG *)&lock->Ptr, value + 2, value) == value) {
            return;
        }
        Sleep(1);
    }
}

THUNK(void, ReleaseSRWLockShared, 4, (SRWLOCK *lock))
{
    typedef void (WINAPI *native_fn)(SRWLOCK *);
    native_fn native = (native_fn)legacy_kernel_proc("ReleaseSRWLockShared");
    if (native != NULL) {
        native(lock);
        return;
    }
    InterlockedExchangeAdd((volatile LONG *)&lock->Ptr, -2);
}

THUNK(BOOL, SleepConditionVariableSRW, 16, (CONDITION_VARIABLE *condition, SRWLOCK *lock, DWORD timeout, ULONG flags))
{
    typedef BOOL (WINAPI *native_fn)(CONDITION_VARIABLE *, SRWLOCK *, DWORD, ULONG);
    native_fn native = (native_fn)legacy_kernel_proc("SleepConditionVariableSRW");
    if (native != NULL) {
        return native(condition, lock, timeout, flags);
    }
    LONG generation = InterlockedCompareExchange((volatile LONG *)&condition->Ptr, 0, 0);
    DWORD start = GetTickCount();
    BOOL result = TRUE;
    if (flags & CONDITION_VARIABLE_LOCKMODE_SHARED) {
        compat_ReleaseSRWLockShared(lock);
    } else {
        compat_ReleaseSRWLockExclusive(lock);
    }
    while (InterlockedCompareExchange((volatile LONG *)&condition->Ptr, 0, 0) == generation) {
        if (timeout != INFINITE && GetTickCount() - start >= timeout) {
            result = FALSE;
            break;
        }
        Sleep(1);
    }
    if (flags & CONDITION_VARIABLE_LOCKMODE_SHARED) {
        compat_AcquireSRWLockShared(lock);
    } else {
        compat_AcquireSRWLockExclusive(lock);
    }
    if (!result) {
        SetLastError(ERROR_TIMEOUT);
    }
    return result;
}

THUNK(void, WakeAllConditionVariable, 4, (CONDITION_VARIABLE *condition))
{
    typedef void (WINAPI *native_fn)(CONDITION_VARIABLE *);
    native_fn native = (native_fn)legacy_kernel_proc("WakeAllConditionVariable");
    if (native != NULL) {
        native(condition);
        return;
    }
    InterlockedIncrement((volatile LONG *)&condition->Ptr);
}

THUNK(BOOL, InitOnceExecuteOnce, 16, (INIT_ONCE *once, PINIT_ONCE_FN callback, void *parameter, void **context))
{
    typedef BOOL (WINAPI *native_fn)(INIT_ONCE *, PINIT_ONCE_FN, void *, void **);
    native_fn native = (native_fn)legacy_kernel_proc("InitOnceExecuteOnce");
    if (native != NULL) {
        return native(once, callback, parameter, context);
    }
    for (;;) {
        LONG state = InterlockedCompareExchange((volatile LONG *)&once->Ptr, 1, 0);
        if ((state & 3) == 2) {
            if (context != NULL) {
                *context = (void *)(ULONG_PTR)(state & ~3);
            }
            return TRUE;
        }
        if (state == 0) {
            void *value = NULL;
            if (!callback(once, parameter, &value)) {
                InterlockedExchange((volatile LONG *)&once->Ptr, 0);
                return FALSE;
            }
            if (((ULONG_PTR)value & 3) != 0) {
                InterlockedExchange((volatile LONG *)&once->Ptr, 0);
                SetLastError(ERROR_INVALID_PARAMETER);
                return FALSE;
            }
            InterlockedExchange((volatile LONG *)&once->Ptr, (LONG)((ULONG_PTR)value | 2));
            if (context != NULL) {
                *context = value;
            }
            return TRUE;
        }
        Sleep(1);
    }
}

THUNK(DWORD, GetThreadId, 4, (HANDLE thread))
{
    typedef DWORD (WINAPI *native_fn)(HANDLE);
    native_fn native = (native_fn)legacy_kernel_proc("GetThreadId");
    if (native != NULL) {
        return native(thread);
    }
    typedef LONG (WINAPI *query_fn)(HANDLE, int, void *, ULONG, ULONG *);
    typedef struct {
        LONG exit_status;
        void *teb;
        ULONG_PTR process_id;
        ULONG_PTR thread_id;
        ULONG_PTR affinity;
        LONG priority;
        LONG base_priority;
    } thread_basic_info;
    query_fn query = (query_fn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread");
    thread_basic_info info;
    LONG status = query(thread, 0, &info, sizeof(info), NULL);
    if (status < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return 0;
    }
    return (DWORD)info.thread_id;
}

// NT4 has a single processor group. Preserve affinity selection in that group.
THUNK(WORD, GetActiveProcessorGroupCount, 0, (void)) { return 1; }
THUNK(BOOL, GetNumaProcessorNodeEx, 8, (PROCESSOR_NUMBER *processor, USHORT *node))
{
    if (processor == NULL || node == NULL || processor->Group != 0) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *node = 0;
    return TRUE;
}
THUNK(BOOL, SetThreadGroupAffinity, 12, (HANDLE thread, const GROUP_AFFINITY *affinity, GROUP_AFFINITY *previous))
{
    if (affinity == NULL || affinity->Group != 0) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    DWORD_PTR old = SetThreadAffinityMask(thread, affinity->Mask);
    if (old == 0) {
        return FALSE;
    }
    if (previous != NULL) {
        memset(previous, 0, sizeof(*previous));
        previous->Mask = old;
    }
    return TRUE;
}
THUNK(BOOL, GetThreadIdealProcessorEx, 8, (HANDLE thread, PROCESSOR_NUMBER *processor))
{
    // There is no query-only ideal-processor API on Windows 2000.
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}
THUNK(BOOL, SetThreadIdealProcessorEx, 12, (HANDLE thread, PROCESSOR_NUMBER *processor, PROCESSOR_NUMBER *previous))
{
    if (processor == NULL || processor->Group != 0) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    DWORD old = SetThreadIdealProcessor(thread, processor->Number);
    if (old == (DWORD)-1) {
        return FALSE;
    }
    if (previous != NULL) {
        memset(previous, 0, sizeof(*previous));
        previous->Number = (BYTE)old;
    }
    return TRUE;
}
THUNK(BOOL, QueryThreadCycleTime, 8, (HANDLE thread, ULONG64 *cycles))
{
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

THUNK(HANDLE, CreateActCtxW, 4, (const ACTCTXW *context))
{
    typedef HANDLE (WINAPI *native_fn)(const ACTCTXW *);
    native_fn native = (native_fn)legacy_kernel_proc("CreateActCtxW");
    if (native != NULL) {
        return native(context);
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return INVALID_HANDLE_VALUE;
}
THUNK(BOOL, ActivateActCtx, 8, (HANDLE context, ULONG_PTR *cookie))
{
    typedef BOOL (WINAPI *native_fn)(HANDLE, ULONG_PTR *);
    native_fn native = (native_fn)legacy_kernel_proc("ActivateActCtx");
    if (native != NULL) {
        return native(context, cookie);
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}
THUNK(BOOL, DeactivateActCtx, 8, (DWORD flags, ULONG_PTR cookie))
{
    typedef BOOL (WINAPI *native_fn)(DWORD, ULONG_PTR);
    native_fn native = (native_fn)legacy_kernel_proc("DeactivateActCtx");
    if (native != NULL) {
        return native(flags, cookie);
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}
THUNK(void, ReleaseActCtx, 4, (HANDLE context))
{
    typedef void (WINAPI *native_fn)(HANDLE);
    native_fn native = (native_fn)legacy_kernel_proc("ReleaseActCtx");
    if (native != NULL) {
        native(context);
    }
}
THUNK(HRESULT, CoRegisterInitializeSpy, 8, (void *spy, ULARGE_INTEGER *cookie)) { return E_NOTIMPL; }
THUNK(HRESULT, CoRevokeInitializeSpy, 8, (ULARGE_INTEGER cookie)) { return E_NOTIMPL; }
THUNK(HRESULT, WerRegisterRuntimeExceptionModule, 8, (const WCHAR *module, void *context)) { return E_NOTIMPL; }

THUNK(ULONG, EventRegister, 16, (const GUID *provider, void *callback, void *context, ULONGLONG *handle))
{
    typedef ULONG (WINAPI *native_fn)(const GUID *, void *, void *, ULONGLONG *);
    native_fn native = (native_fn)GetProcAddress(GetModuleHandleA("advapi32.dll"), "EventRegister");
    if (native != NULL) {
        return native(provider, callback, context, handle);
    }
    if (handle != NULL) {
        *handle = 0;
    }
    return ERROR_NOT_SUPPORTED;
}
THUNK(ULONG, EventWrite, 20, (ULONGLONG handle, const void *descriptor, ULONG count, const void *data))
{
    typedef ULONG (WINAPI *native_fn)(ULONGLONG, const void *, ULONG, const void *);
    native_fn native = (native_fn)GetProcAddress(GetModuleHandleA("advapi32.dll"), "EventWrite");
    return native != NULL ? native(handle, descriptor, count, data) : ERROR_NOT_SUPPORTED;
}
THUNK(ULONG, EventWriteTransfer, 28, (ULONGLONG handle, const void *descriptor, const GUID *activity,
    const GUID *related, ULONG count, const void *data))
{
    typedef ULONG (WINAPI *native_fn)(ULONGLONG, const void *, const GUID *, const GUID *, ULONG, const void *);
    native_fn native = (native_fn)GetProcAddress(GetModuleHandleA("advapi32.dll"), "EventWriteTransfer");
    return native != NULL ? native(handle, descriptor, activity, related, count, data) : ERROR_NOT_SUPPORTED;
}
// EventSetInformation is optional even on Windows 7. ETW registration and
// ordinary writes still work when extended provider information is unsupported.
THUNK(ULONG, EventSetInformation, 20, (ULONGLONG handle, ULONG info_class, void *data, ULONG size))
{
    typedef ULONG (WINAPI *native_fn)(ULONGLONG, ULONG, void *, ULONG);
    native_fn native = (native_fn)GetProcAddress(GetModuleHandleA("advapi32.dll"), "EventSetInformation");
    return native != NULL ? native(handle, info_class, data, size) : ERROR_NOT_SUPPORTED;
}

THUNK(DWORD, GetFileVersionInfoSizeExW, 12, (DWORD flags, const WCHAR *path, DWORD *handle))
{
    return GetFileVersionInfoSizeW(path, handle);
}
THUNK(BOOL, GetFileVersionInfoExW, 20, (DWORD flags, const WCHAR *path, DWORD handle, DWORD size, void *data))
{
    return GetFileVersionInfoW(path, handle, size, data);
}

THUNK(PSLIST_ENTRY, InterlockedFlushSList, 4, (SLIST_HEADER *head))
{
    typedef PSLIST_ENTRY (WINAPI *native_fn)(SLIST_HEADER *);
    native_fn native = (native_fn)legacy_kernel_proc("InterlockedFlushSList");
    if (native != NULL) {
        return native(head);
    }
    // The x86 header packs Next/Depth/Sequence into an aligned 64-bit word.
    // cmpxchg8b is available on the selected i686 baseline. Empty the list and
    // advance its sequence in the same atomic operation as the native API.
    volatile unsigned long long *value = (volatile unsigned long long *)head;
    unsigned long long old = __sync_val_compare_and_swap(value, 0, 0);
    while ((DWORD)old != 0) {
        unsigned long long replacement = ((old >> 48) + 1) << 48;
        unsigned long long observed = __sync_val_compare_and_swap(value, old, replacement);
        if (observed == old) {
            return (PSLIST_ENTRY)(ULONG_PTR)(DWORD)old;
        }
        old = observed;
    }
    return NULL;
}

static LCID legacy_locale(const WCHAR *name)
{
    if (name == NULL) {
        return GetUserDefaultLCID();
    }
    if (*name == 0) {
        return 0x0409;
    }
    // Named globalization is outside the initial invariant runtime profile.
    SetLastError(ERROR_INVALID_PARAMETER);
    return 0;
}

THUNK(int, GetLocaleInfoEx, 16, (const WCHAR *name, LCTYPE type, WCHAR *data, int count))
{
    typedef int (WINAPI *native_fn)(const WCHAR *, LCTYPE, WCHAR *, int);
    native_fn native = (native_fn)legacy_kernel_proc("GetLocaleInfoEx");
    if (native != NULL) {
        return native(name, type, data, count);
    }
    LCID locale = legacy_locale(name);
    return locale == 0 ? 0 : GetLocaleInfoW(locale, type, data, count);
}

THUNK(int, LCMapStringEx, 36, (const WCHAR *name, DWORD flags, const WCHAR *source, int length,
    WCHAR *destination, int capacity, NLSVERSIONINFO *version, void *reserved, LPARAM parameter))
{
    typedef int (WINAPI *native_fn)(const WCHAR *, DWORD, const WCHAR *, int, WCHAR *, int, NLSVERSIONINFO *, void *, LPARAM);
    native_fn native = (native_fn)legacy_kernel_proc("LCMapStringEx");
    if (native != NULL) {
        return native(name, flags, source, length, destination, capacity, version, reserved, parameter);
    }
    LCID locale = legacy_locale(name);
    if (locale == 0 || version != NULL || reserved != NULL || parameter != 0) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    return LCMapStringW(locale, flags, source, length, destination, capacity);
}

THUNK(BOOL, CancelIoEx, 8, (HANDLE file, OVERLAPPED *overlapped))
{
    typedef BOOL (WINAPI *native_fn)(HANDLE, OVERLAPPED *);
    native_fn native = (native_fn)legacy_kernel_proc("CancelIoEx");
    if (native != NULL) {
        return native(file, overlapped);
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

THUNK(BOOL, SetThreadStackGuarantee, 4, (ULONG *size))
{
    typedef BOOL (WINAPI *native_fn)(ULONG *);
    native_fn native = (native_fn)legacy_kernel_proc("SetThreadStackGuarantee");
    if (native != NULL) {
        return native(size);
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

// NT4 has neither timer queues nor thread-pool timers. CoreCLR's only native
// consumer is the optional delayed MulticoreJit profile writer, which explicitly
// handles a failed CreateThreadpoolTimer. Managed Timer/Task use the portable pool.
THUNK(PTP_TIMER, CreateThreadpoolTimer, 12, (PTP_TIMER_CALLBACK callback, void *context, TP_CALLBACK_ENVIRON *environment))
{
    typedef PTP_TIMER (WINAPI *native_fn)(PTP_TIMER_CALLBACK, void *, TP_CALLBACK_ENVIRON *);
    native_fn native = (native_fn)legacy_kernel_proc("CreateThreadpoolTimer");
    if (native != NULL) {
        return native(callback, context, environment);
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return NULL;
}

THUNK(void, SetThreadpoolTimer, 16, (PTP_TIMER timer, const FILETIME *due, DWORD period, DWORD window))
{
    typedef void (WINAPI *native_fn)(PTP_TIMER, const FILETIME *, DWORD, DWORD);
    native_fn native = (native_fn)legacy_kernel_proc("SetThreadpoolTimer");
    if (native != NULL) {
        native(timer, due, period, window);
        return;
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
}

THUNK(void, CloseThreadpoolTimer, 4, (PTP_TIMER timer))
{
    typedef void (WINAPI *native_fn)(PTP_TIMER);
    native_fn native = (native_fn)legacy_kernel_proc("CloseThreadpoolTimer");
    if (native != NULL) {
        native(timer);
        return;
    }
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
}

// COM+ contexts arrived in Windows 2000. Preserve explicit failure on NT4;
// ordinary managed execution does not require these optional COM contexts.
THUNK(HRESULT, CoGetContextToken, 4, (ULONG_PTR *token))
{
    typedef HRESULT (WINAPI *native_fn)(ULONG_PTR *);
    native_fn native = (native_fn)GetProcAddress(GetModuleHandleW(L"ole32.dll"), "CoGetContextToken");
    if (native != NULL) {
        return native(token);
    }
    if (token != NULL) {
        *token = 0;
    }
    return E_NOTIMPL;
}

THUNK(HRESULT, CoGetObjectContext, 8, (const IID *iid, void **context))
{
    typedef HRESULT (WINAPI *native_fn)(const IID *, void **);
    native_fn native = (native_fn)GetProcAddress(GetModuleHandleW(L"ole32.dll"), "CoGetObjectContext");
    if (native != NULL) {
        return native(iid, context);
    }
    if (context != NULL) {
        *context = NULL;
    }
    return E_NOINTERFACE;
}

THUNK(BOOL, SetSecurityDescriptorControl, 12, (void *descriptor, SECURITY_DESCRIPTOR_CONTROL interest, SECURITY_DESCRIPTOR_CONTROL set))
{
    typedef BOOL (WINAPI *native_fn)(void *, SECURITY_DESCRIPTOR_CONTROL, SECURITY_DESCRIPTOR_CONTROL);
    native_fn native = (native_fn)GetProcAddress(GetModuleHandleW(L"advapi32.dll"), "SetSecurityDescriptorControl");
    if (native != NULL) {
        return native(descriptor, interest, set);
    }
    // Do not silently weaken an ACL operation. Diagnostic IPC is not qualified.
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

__attribute__((naked)) THUNK(void, RtlCaptureContext, 4, (CONTEXT *context))
{
    // Capture the caller without relying on an API introduced after NT4.
    // A temporary aligned FXSAVE area is necessary because CONTEXT itself need
    // not place ExtendedRegisters at a 16-byte aligned address on x86.
    __asm__ volatile(
        ".intel_syntax noprefix\n"
        "pushfd\n pushad\n mov ebp, [esp+40]\n"
        "mov dword ptr [ebp], 0x1002f\n"
        "mov eax, [esp]\n mov [ebp+156], eax\n"
        "mov eax, [esp+4]\n mov [ebp+160], eax\n"
        "mov eax, [esp+8]\n mov [ebp+180], eax\n"
        "mov eax, [esp+16]\n mov [ebp+164], eax\n"
        "mov eax, [esp+20]\n mov [ebp+168], eax\n"
        "mov eax, [esp+24]\n mov [ebp+172], eax\n"
        "mov eax, [esp+28]\n mov [ebp+176], eax\n"
        "mov eax, [esp+32]\n mov [ebp+192], eax\n"
        "mov eax, [esp+36]\n mov [ebp+184], eax\n"
        "lea eax, [esp+44]\n mov [ebp+196], eax\n"
        "xor eax, eax\n mov ax, gs\n mov [ebp+140], eax\n"
        "mov ax, fs\n mov [ebp+144], eax\n"
        "mov ax, es\n mov [ebp+148], eax\n"
        "mov ax, ds\n mov [ebp+152], eax\n"
        "mov ax, cs\n mov [ebp+188], eax\n"
        "mov ax, ss\n mov [ebp+200], eax\n"
        "fnsave [ebp+28]\n frstor [ebp+28]\n"
        "mov ebx, esp\n sub esp, 528\n and esp, -16\n fxsave [esp]\n"
        "mov esi, esp\n lea edi, [ebp+204]\n mov ecx, 128\n cld\n rep movsd\n"
        "mov esp, ebx\n popad\n popfd\n ret 4\n"
        ".att_syntax prefix\n");
}

// NT4's exception dispatch restores the legacy FP area but not XMM state.
// Use an aligned scratch area because CONTEXT.ExtendedRegisters is unaligned.
__attribute__((naked)) void __stdcall CoreCLRLegacyRestoreXmmState(CONTEXT *context)
{
    __asm__ volatile(
        ".intel_syntax noprefix\n"
        "push ebx\n push esi\n push edi\n mov eax, [esp+16]\n"
        "mov ebx, esp\n sub esp, 528\n and esp, -16\n"
        "lea esi, [eax+204]\n mov edi, esp\n mov ecx, 128\n cld\n rep movsd\n"
        "fxrstor [esp]\n mov esp, ebx\n pop edi\n pop esi\n pop ebx\n ret 4\n"
        ".att_syntax prefix\n");
}

typedef BOOLEAN (NTAPI *prefix_unicode_fn)(const UNICODE_STRING *, const UNICODE_STRING *, BOOLEAN);

static DWORD write_dos_file_path(const UNICODE_STRING *name, wchar_t *path, DWORD capacity, prefix_unicode_fn prefix)
{
    DWORD name_length = name->Length / sizeof(wchar_t);
    DWORD drives = GetLogicalDrives();
    wchar_t drive[] = L"A:";
    for (; drives != 0; drives >>= 1, ++drive[0]) {
        wchar_t mapping[1024];
        if (!(drives & 1) || !QueryDosDeviceW(drive, mapping, sizeof(mapping) / sizeof(mapping[0]))) {
            continue;
        }

        DWORD device_length = lstrlenW(mapping);
        USHORT device_bytes = (USHORT)(device_length * sizeof(wchar_t));
        UNICODE_STRING device = {device_bytes, device_bytes, mapping};
        if (!prefix(&device, name, TRUE) ||
            (device_length < name_length && name->Buffer[device_length] != L'\\')) {
            continue;
        }

        DWORD suffix_length = name_length - device_length;
        DWORD length = 6 + (suffix_length != 0 ? suffix_length : 1);
        if (capacity <= length) {
            return length + 1;
        }

        memcpy(path, L"\\\\?\\", 4 * sizeof(wchar_t));
        path[4] = drive[0];
        path[5] = L':';
        if (suffix_length != 0) {
            memcpy(path + 6, name->Buffer + device_length, suffix_length * sizeof(wchar_t));
        } else {
            path[6] = L'\\';
        }
        path[length] = 0;
        return length;
    }
    return 0;
}

THUNK(DWORD, GetFinalPathNameByHandleW, 16, (HANDLE file, wchar_t *path, DWORD capacity, DWORD flags))
{
    typedef DWORD (WINAPI *final_path_fn)(HANDLE, wchar_t *, DWORD, DWORD);
    HMODULE kernel = GetModuleHandleA("kernel32.dll");
    final_path_fn native = (final_path_fn)GetProcAddress(kernel, "GetFinalPathNameByHandleW");
    if (native != NULL) {
        return native(file, path, capacity, flags);
    }

    /* The NT4 fallback implements the normalized DOS path used by managed path queries. */
    if (flags != (FILE_NAME_NORMALIZED | VOLUME_NAME_DOS)) {
        SetLastError(ERROR_NOT_SUPPORTED);
        return 0;
    }

    typedef NTSTATUS (NTAPI *query_object_fn)(HANDLE, OBJECT_INFORMATION_CLASS, void *, ULONG, ULONG *);
    typedef ULONG (NTAPI *nt_status_error_fn)(NTSTATUS);
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    query_object_fn query = (query_object_fn)GetProcAddress(ntdll, "NtQueryObject");
    nt_status_error_fn status_error = (nt_status_error_fn)GetProcAddress(ntdll, "RtlNtStatusToDosError");
    prefix_unicode_fn prefix = (prefix_unicode_fn)GetProcAddress(ntdll, "RtlPrefixUnicodeString");

    /* NT returns the canonical NTFS name through ObjectNameInformation,
       including when the open traversed junctions in parent components. */
    union {
        UNICODE_STRING name;
        wchar_t buffer[MAX_PATH + 32];
    } local_name;
    UNICODE_STRING *name = &local_name.name;
    ULONG bytes = 0;
    NTSTATUS status = query(file, ObjectNameInformation, name, sizeof(local_name), &bytes);
    HANDLE heap = NULL;
    if (status < 0 && bytes > sizeof(local_name)) {
        heap = GetProcessHeap();
        name = HeapAlloc(heap, 0, bytes);
        if (name == NULL) {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        status = query(file, ObjectNameInformation, name, bytes, &bytes);
    }

    DWORD length = status < 0 ? 0 : write_dos_file_path(name, path, capacity, prefix);
    DWORD error = status < 0 ? status_error(status) : ERROR_PATH_NOT_FOUND;
    if (heap != NULL) {
        HeapFree(heap, 0, name);
    }
    if (length == 0) {
        SetLastError(error);
    }
    return length;
}

// Native AOT binds these at link time. CoreCLR must also expose the fallbacks
// when resolving managed P/Invokes, without substituting similarly named exports
// in an application's own DLL. Newer hosts retain their native implementations.
FARPROC WINAPI CoreCLRLegacyGetProcAddress(HMODULE module, const char *name)
{
    FARPROC result = GetProcAddress(module, name);
    DWORD error = GetLastError();
    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    if ((ULONG_PTR)name <= 0xffff) {
        SetLastError(error);
        return result;
    }

#define LEGACY_ENTRY(function) if (strcmp(name, #function) == 0) { SetLastError(error); return (FARPROC)compat_##function; }
    if (module == kernel) {
        if (strcmp(name, "GetProcAddress") == 0) {
            SetLastError(error);
            return (FARPROC)CoreCLRLegacyGetProcAddress;
        }
        // These wrappers retain native VT where available and translate it on
        // older NT consoles. Mode tracking and writes must use the same state.
        LEGACY_ENTRY(GetConsoleMode)
        LEGACY_ENTRY(SetConsoleMode)
        LEGACY_ENTRY(WriteFile)
        // NT4 also needs its trailing-slash normalization on the existing API.
        LEGACY_ENTRY(GetFullPathNameW)
        // FLS can be present before basic find information (XP x64).
        // The wrapper retains the native result where the request is supported.
        LEGACY_ENTRY(FindFirstFileExW)
        // FLS is present on XP x64, before the DLL-search flags. The loader
        // wrapper checks that capability and preserves native loads on newer NT.
        if (strcmp(name, "LoadLibraryExW") == 0) {
            SetLastError(error);
            return (FARPROC)restricted_load_library_ex_w;
        }
        if (result == NULL) {
            LEGACY_ENTRY(GetLongPathNameW)
            LEGACY_ENTRY(QueryUnbiasedInterruptTime)
            LEGACY_ENTRY(GetCurrentProcessorNumberEx)
            LEGACY_ENTRY(GetMaximumProcessorGroupCount)
            LEGACY_ENTRY(GetActiveProcessorGroupCount)
            LEGACY_ENTRY(GetNumaHighestNodeNumber)
            LEGACY_ENTRY(GetNumaProcessorNodeEx)
            LEGACY_ENTRY(GetLogicalProcessorInformation)
            LEGACY_ENTRY(GetLargePageMinimum)
            LEGACY_ENTRY(VirtualAllocExNuma)
            LEGACY_ENTRY(InitializeSRWLock)
            LEGACY_ENTRY(AcquireSRWLockExclusive)
            LEGACY_ENTRY(AcquireSRWLockShared)
            LEGACY_ENTRY(ReleaseSRWLockExclusive)
            LEGACY_ENTRY(ReleaseSRWLockShared)
            LEGACY_ENTRY(SleepConditionVariableSRW)
            LEGACY_ENTRY(WakeAllConditionVariable)
            LEGACY_ENTRY(InitOnceExecuteOnce)
            LEGACY_ENTRY(GetThreadIOPendingFlag)
            LEGACY_ENTRY(GetSystemTimes)
            LEGACY_ENTRY(GetFileSizeEx)
            LEGACY_ENTRY(SetFilePointerEx)
            LEGACY_ENTRY(GlobalMemoryStatusEx)
            LEGACY_ENTRY(GetFileInformationByHandleEx)
            LEGACY_ENTRY(SetFileInformationByHandle)
            LEGACY_ENTRY(GetFinalPathNameByHandleW)
            LEGACY_ENTRY(GetDynamicTimeZoneInformation)
            LEGACY_ENTRY(GetNativeSystemInfo)
            LEGACY_ENTRY(CreateEventExW)
            LEGACY_ENTRY(CreateMutexExW)
            LEGACY_ENTRY(CreateSemaphoreExW)
            LEGACY_ENTRY(WaitOnAddress)
            LEGACY_ENTRY(WakeByAddressSingle)
            LEGACY_ENTRY(GetQueuedCompletionStatusEx)
            LEGACY_ENTRY(CancelIoEx)
            LEGACY_ENTRY(GetModuleHandleExW)
            LEGACY_ENTRY(GetProcessId)
            LEGACY_ENTRY(GetThreadId)
            LEGACY_ENTRY(IsWow64Process)
            LEGACY_ENTRY(SetThreadErrorMode)
            LEGACY_ENTRY(GetLocaleInfoEx)
            LEGACY_ENTRY(LCMapStringEx)
        }
    } else if (result == NULL && module == GetModuleHandleW(L"ntdll.dll")) {
        // NT4's version query is GetVersionExW, not RtlGetVersion.
        LEGACY_ENTRY(RtlGetVersion)
    } else if (result == NULL && module != NULL && module == GetModuleHandleW(L"advapi32.dll")) {
        LEGACY_ENTRY(EventSetInformation)
    } else if (result == NULL && module == GetModuleHandleW(L"ole32.dll")) {
        LEGACY_ENTRY(CoGetApartmentType)
    }
#undef LEGACY_ENTRY
    SetLastError(error);
    return result;
}

HMODULE WINAPI CoreCLRLegacyLoadLibrary(const WCHAR *name)
{
    // Consult only a known facade after the normal search has failed. Build its
    // absolute path from this runtime, with no additional current-directory search.
    if (lstrcmpiW(name, L"api-ms-win-core-synch-l1-2-0.dll") == 0) {
        // This contract contains WaitOnAddress/WakeByAddress*. It is not a file
        // on NT4. Resolve through kernel32 and the scoped P/Invoke fallbacks.
        WCHAR systemKernel[MAX_PATH];
        DWORD length = GetModuleFileNameW(GetModuleHandleW(L"kernel32.dll"), systemKernel, MAX_PATH);
        return length != 0 && length < MAX_PATH ? LoadLibraryW(systemKernel) : NULL;
    }
    const WCHAR *facade;
    if (lstrcmpiW(name, L"bcrypt.dll") == 0) {
        facade = L"winnt4_bcrypt.dll";
    } else if (lstrcmpiW(name, L"ucrtbase.dll") == 0) {
        facade = L"winnt4_ucrt.dll";
    } else {
        return NULL;
    }
    // The Windows 7 DLL-search update does not install the UCRT. Normal
    // loading has already failed; allow the allocation-only facade separately
    // from the existing policy for the CNG facade.
    if (legacy_kernel_proc("AddDllDirectory") != NULL && lstrcmpiW(name, L"ucrtbase.dll") != 0) {
        return NULL;
    }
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
    DWORD count = lstrlenW(facade) + 1;
    if (length == 0 || length + count > MAX_PATH) {
        return NULL;
    }
    memcpy(path + length, facade, count * sizeof(WCHAR));
    return LoadLibraryW(path);
}
