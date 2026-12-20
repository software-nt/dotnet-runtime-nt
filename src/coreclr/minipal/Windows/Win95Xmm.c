// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// One shared virtual XMM register file per thread, including during DLL CRT
// startup. A separate copy in each runtime DLL would lose register state at
// every DLL boundary. This module itself has no CRT or SSE dependency.
#include <stddef.h>
#define WIN9X_CORECLR
#define Win95Initialize Win95AotInitialize
#define Win95CreateThread Win95AotCreateThread
#include "../../nativeaot/BuildIntegration/Win95Xmm.c"
#undef Win95Initialize
#undef Win95CreateThread
#include "Win95LoadConfig.inc"

void *memcpy(void *destination, const void *source, size_t count)
{
    volatile BYTE *to = destination;
    const volatile BYTE *from = source;
    for (size_t i = 0; i < count; ++i) {
        to[i] = from[i];
    }
    return destination;
}

void *memset(void *destination, int value, size_t count)
{
    volatile BYTE *to = destination;
    for (size_t i = 0; i < count; ++i) {
        to[i] = (BYTE)value;
    }
    return destination;
}

BOOL __cdecl Win95Initialize(void)
{
    return win95_xmm_tls != TLS_OUT_OF_INDEXES;
}

typedef struct {
    void *previous;
    void *handler;
    EXCEPTION_RECORD *fault;
    void *resume;
} win95_emulation_guard;

extern int __cdecl Win95GuardedCall(int (__cdecl *callback)(void *), void *argument, EXCEPTION_RECORD *fault);

EXCEPTION_DISPOSITION __cdecl Win95EmulationFaultHandler(EXCEPTION_RECORD *record,
    win95_emulation_guard *frame, CONTEXT *context, void *dispatch)
{
    if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || record->ExceptionFlags != 0) {
        return ExceptionContinueSearch;
    }
    *frame->fault = *record;
    context->Eip = (DWORD)frame->resume;
    context->Esp = (DWORD)frame;
    return ExceptionContinueExecution;
}

typedef struct {
    CONTEXT *context;
    win95_xmm_state *state;
} win95_emulation_call;

static int __cdecl emulate_with_guard(void *argument)
{
    win95_emulation_call *call = argument;
    return emulate_xmm(call->context, call->state);
}

static DWORD emulated_memory_address(const CONTEXT *context)
{
    BYTE code[15]; SIZE_T read;
    if (!ReadProcessMemory(GetCurrentProcess(), (const void *)context->Eip, code, sizeof(code), &read) || read != sizeof(code)) {
        return ~0u;
    }
    const BYTE *p = code;
    if (*p == 0x66 || *p == 0xf2 || *p == 0xf3) { ++p; }
    if (*p++ != 0x0f) { return ~0u; }
    unsigned opcode = *p++;
    if (opcode == 0x38 || opcode == 0x3a) { ++p; }
    unsigned form = *p++;
    return (form >> 6) == 3 ? ~0u : (DWORD)operand_address((CONTEXT *)context, form, &p);
}

BOOL __cdecl Win95TryEmulate(EXCEPTION_RECORD *record, CONTEXT *context)
{
    if (record->ExceptionFlags != 0 || record->ExceptionCode != EXCEPTION_ILLEGAL_INSTRUCTION) {
        return FALSE;
    }
    DWORD error = GetLastError();
    win95_xmm_state *state = win95_xmm_tls == TLS_OUT_OF_INDEXES ? NULL : TlsGetValue(win95_xmm_tls);
    if (state == NULL) { SetLastError(error); return FALSE; }

    // SSE operands can fault too. Recover inside the integer-only emulator,
    // undo partial register changes, and dispatch the AV at the original JIT PC.
    // Otherwise a null floating-point field access looks like a native CLR crash.
    // Win95's native dispatch context predates the 512-byte SSE extension.
    // The decoder changes only its original x86 control/integer register area.
    CONTEXT saved_context;
    memcpy(&saved_context, context, offsetof(CONTEXT, ExtendedRegisters));
    win95_xmm_state saved_state = *state;
    EXCEPTION_RECORD fault;
    win95_emulation_call call = { context, state };
    int handled = Win95GuardedCall(emulate_with_guard, &call, &fault);
    if (handled == -1) {
        if (state->holding_softfloat_lock) {
            state->holding_softfloat_lock = FALSE;
            InterlockedExchange(&softfloat_busy, 0);
        }
        memcpy(context, &saved_context, offsetof(CONTEXT, ExtendedRegisters));
        *state = saved_state;
        record->ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
        record->ExceptionFlags = 0;
        record->NumberParameters = 2;
        record->ExceptionInformation[0] = fault.ExceptionInformation[0];
        record->ExceptionInformation[1] = emulated_memory_address(context);
        record->ExceptionAddress = (void *)context->Eip;
        handled = FALSE;
    }
    SetLastError(error);
    return handled;
}

void __cdecl Win95CopyXmmState(CONTEXT *context)
{
    DWORD error = GetLastError();
    win95_xmm_state *state = win95_xmm_tls == TLS_OUT_OF_INDEXES ? NULL : TlsGetValue(win95_xmm_tls);
    if (state != NULL) {
        copy_xmm(context->ExtendedRegisters + 160, state->xmm[0], 128);
        memcpy(context->ExtendedRegisters + 24, &state->mxcsr, sizeof(state->mxcsr));
    }
    SetLastError(error);
}

static DWORD WINAPI CoreCLRWin95ThreadStart(void *argument)
{
    win95_thread *start = argument;
    LPTHREAD_START_ROUTINE callback = start->start;
    void *context = start->argument;
    HeapFree(GetProcessHeap(), 0, start);
    // The loader initialized this thread's heap-backed register file before
    // entering the callback. Retain it for dependent DLLs' thread-detach CRT.
    return Win95CallThread(callback, context);
}

HANDLE Win95CreateThread(Win95CreateThreadFn native, SECURITY_ATTRIBUTES *security, SIZE_T size,
    LPTHREAD_START_ROUTINE start, void *argument, DWORD flags, DWORD *id)
{
    DWORD local_id;
    if (win95_xmm_tls == TLS_OUT_OF_INDEXES) {
        return native(security, size, start, argument, flags, id != NULL ? id : &local_id);
    }
    win95_thread *context = HeapAlloc(GetProcessHeap(), 0, sizeof(*context));
    if (context == NULL) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    context->start = start;
    context->argument = argument;
    HANDLE thread = native(security, size, CoreCLRWin95ThreadStart, context, flags, id != NULL ? id : &local_id);
    if (thread == NULL) {
        DWORD error = GetLastError();
        HeapFree(GetProcessHeap(), 0, context);
        SetLastError(error);
    }
    return thread;
}

BOOL WINAPI Win95XmmDllEntry(HINSTANCE instance, DWORD reason, void *reserved)
{
    if ((GetVersion() & 0x8000ffffu) != 0x80000004u) {
        return TRUE;
    }
    if (reason == DLL_PROCESS_ATTACH) {
        return Win95AotInitialize();
    }
    if (reason == DLL_THREAD_ATTACH) {
        win95_xmm_state *state = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*state));
        if (state == NULL) {
            ExitProcess(ERROR_NOT_ENOUGH_MEMORY);
        }
        state->mxcsr = 0x1f80;
        if (!TlsSetValue(win95_xmm_tls, state)) {
            ExitProcess(ERROR_NOT_ENOUGH_MEMORY);
        }
    } else if (reason == DLL_THREAD_DETACH) {
        void *state = TlsGetValue(win95_xmm_tls);
        TlsSetValue(win95_xmm_tls, NULL);
        if (state != NULL && state != &main_xmm) {
            HeapFree(GetProcessHeap(), 0, state);
        }
    }
    return TRUE;
}
