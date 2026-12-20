// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// Win95 reports -1 rather than the access-violation address. Recover only an
// unambiguous 32-bit memory operand; unknown encodings remain access violations.
// The caller limits this decoder to faults in managed code. It does not execute
// the instruction or read its memory operand.
static DWORD win95_context_register(const CONTEXT *context, unsigned reg)
{
    switch (reg)
    {
        case 0: return context->Eax;
        case 1: return context->Ecx;
        case 2: return context->Edx;
        case 3: return context->Ebx;
        case 4: return context->Esp;
        case 5: return context->Ebp;
        case 6: return context->Esi;
        default: return context->Edi;
    }
}

static DWORD win95_fault_u32(const BYTE *p)
{
    return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}

BOOL __cdecl Win95DecodeFaultAddress(const CONTEXT *context, DWORD *address)
{
    BYTE code[15];
    SIZE_T read;
    DWORD error = GetLastError();
    BOOL copied = ReadProcessMemory(GetCurrentProcess(), (const void *)context->Eip, code, sizeof(code), &read);
    SetLastError(error);
    if (!copied || read != sizeof(code))
    {
        return FALSE;
    }

    unsigned n = 0;
    while (n < 4 && (code[n] == 0x66 || code[n] == 0xf0))
    {
        ++n;
    }
    unsigned opcode = code[n++];
    BOOL modrm;
    if (opcode == 0x0f)
    {
        opcode = code[n++];
        // CMOVcc, SETcc, IMUL and zero/sign-extending integer loads.
        modrm = (opcode >= 0x40 && opcode <= 0x4f) ||
            (opcode >= 0x90 && opcode <= 0x9f) || opcode == 0xaf ||
            opcode == 0xb6 || opcode == 0xb7 || opcode == 0xbe || opcode == 0xbf;
    }
    else
    {
        // Integer ALU, moves, shifts and x87 loads/stores have one memory
        // operand. Exclude LEA, strings, stack operations and control transfers.
        modrm = (opcode <= 0x3b && (opcode & 7) <= 3) ||
            opcode == 0x69 || opcode == 0x6b || opcode == 0x80 || opcode == 0x81 || opcode == 0x83 ||
            (opcode >= 0x84 && opcode <= 0x8b) || opcode == 0xc0 || opcode == 0xc1 ||
            opcode == 0xc6 || opcode == 0xc7 || (opcode >= 0xd0 && opcode <= 0xd3) ||
            (opcode >= 0xd8 && opcode <= 0xdf) || opcode == 0xf6 || opcode == 0xf7 ||
            opcode == 0xfe || (opcode == 0xff && ((code[n] >> 3) & 7) <= 1);
        if (opcode >= 0xa0 && opcode <= 0xa3)
        {
            *address = win95_fault_u32(code + n);
            return TRUE;
        }
    }
    if (!modrm)
    {
        return FALSE;
    }

    unsigned form = code[n++], mod = form >> 6, base = form & 7;
    if (mod == 3)
    {
        return FALSE;
    }
    DWORD result = 0;
    if (base == 4)
    {
        unsigned sib = code[n++], index = (sib >> 3) & 7;
        if (index != 4)
        {
            result = win95_context_register(context, index) << (sib >> 6);
        }
        base = sib & 7;
    }
    if (base == 5 && mod == 0)
    {
        result += win95_fault_u32(code + n);
    }
    else
    {
        result += win95_context_register(context, base);
        if (mod == 1)
        {
            result += (LONG)(signed char)code[n];
        }
        else if (mod == 2)
        {
            result += win95_fault_u32(code + n);
        }
    }
    *address = result;
    return TRUE;
}
