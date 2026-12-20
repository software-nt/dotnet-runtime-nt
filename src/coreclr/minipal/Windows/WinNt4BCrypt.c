// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include <windows.h>
#include <wincrypt.h>

// Only the system-preferred RNG is provided. Other CNG entry points remain
// unavailable. Use the OS provider; do not replace it with a software PRNG.
LONG WINAPI BCryptGenRandom(void *algorithm, BYTE *buffer, ULONG length, ULONG flags)
{
    if (algorithm != NULL || flags != 2 || (buffer == NULL && length != 0))
    {
        return (LONG)0xc000000d; // STATUS_INVALID_PARAMETER
    }
    HCRYPTPROV provider;
    if (!CryptAcquireContextW(&provider, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
    {
        return (LONG)0xc0000001; // STATUS_UNSUCCESSFUL
    }
    BOOL success = CryptGenRandom(provider, length, buffer);
    CryptReleaseContext(provider, 0);
    return success ? 0 : (LONG)0xc0000001;
}
