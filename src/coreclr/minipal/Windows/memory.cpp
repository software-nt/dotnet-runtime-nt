// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
//

#include <windows.h>
#include <inttypes.h>
#include <assert.h>
#include <malloc.h>
#include <string.h>
#include <wchar.h>
#include "minipal.h"

VMToOSInterface::MemoryMapHandle VMToOSInterface::OpenFile(const char16_t* path, bool executable)
{
    DWORD access = executable ? (GENERIC_READ | GENERIC_EXECUTE) : GENERIC_READ;
#ifdef TARGET_WINDOWS_95
    // Win9x rejects GENERIC_EXECUTE in CreateFile. Its mappings are implicitly
    // executable, so mapped assemblies need the supported read access only.
    #pragma warning(push)
    #pragma warning(disable:4996)
    if ((GetVersion() & 0x80000000u) != 0)
    {
        access &= ~GENERIC_EXECUTE;
    }
    #pragma warning(pop)
#endif
    LPCWSTR name = reinterpret_cast<LPCWSTR>(path);
    HANDLE file = CreateFileW(name, access, FILE_SHARE_READ | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE || name == nullptr)
    {
        return file;
    }

    DWORD error = GetLastError();
    size_t length = wcslen(name);
    bool devicePath = length >= 4 && name[0] == L'\\' && name[1] == L'\\' &&
        (name[2] == L'?' || name[2] == L'.') && name[3] == L'\\';
    bool absolutePath = (length >= 3 && name[1] == L':' && (name[2] == L'\\' || name[2] == L'/')) ||
        (length >= 2 && name[0] == L'\\' && name[1] == L'\\');
    if (devicePath || (absolutePath && length < MAX_PATH))
    {
        SetLastError(error);
        return INVALID_HANDLE_VALUE;
    }

    // The native file API still needs a device prefix when the OS or hosting
    // executable does not opt into long paths. Normalize before adding it so
    // relative paths, directory separators and dot segments retain Win32 meaning.
    DWORD capacity = GetFullPathNameW(name, 0, nullptr, nullptr);
    if (capacity == 0)
    {
        return INVALID_HANDLE_VALUE;
    }
    if (length < MAX_PATH && capacity <= MAX_PATH)
    {
        SetLastError(error);
        return INVALID_HANDLE_VALUE;
    }
    if (capacity > 32767)
    {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return INVALID_HANDLE_VALUE;
    }

    HANDLE heap = GetProcessHeap();
    WCHAR* buffer = static_cast<WCHAR*>(HeapAlloc(heap, 0, (static_cast<SIZE_T>(capacity) + 8) * sizeof(WCHAR)));
    if (buffer == nullptr)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return INVALID_HANDLE_VALUE;
    }
    WCHAR* fullPath = buffer + 8;
    DWORD written = GetFullPathNameW(name, capacity, fullPath, nullptr);
    if (written == 0 || written >= capacity)
    {
        error = written == 0 ? GetLastError() : ERROR_INSUFFICIENT_BUFFER;
    }
    else
    {
        LPCWSTR extendedPath = fullPath;
        if (!(written >= 4 && fullPath[0] == L'\\' && fullPath[1] == L'\\' &&
            (fullPath[2] == L'?' || fullPath[2] == L'.') && fullPath[3] == L'\\'))
        {
            if (fullPath[0] == L'\\' && fullPath[1] == L'\\')
            {
                // Replace the two leading UNC separators with \\?\UNC\.
                memcpy(buffer + 2, L"\\\\?\\UNC\\", 8 * sizeof(WCHAR));
                extendedPath = buffer + 2;
            }
            else
            {
                memcpy(buffer + 4, L"\\\\?\\", 4 * sizeof(WCHAR));
                extendedPath = buffer + 4;
            }
        }
        file = CreateFileW(extendedPath, access, FILE_SHARE_READ | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        error = GetLastError();
    }
    HeapFree(heap, 0, buffer);
    SetLastError(error);
    return file;
}

bool VMToOSInterface::CloseFile(MemoryMapHandle fileHandle)
{
    return CloseHandle(fileHandle) != FALSE;
}

bool VMToOSInterface::GetFileSize(MemoryMapHandle fileHandle, uint64_t* size)
{
    LARGE_INTEGER fileSize;
    if (!GetFileSizeEx(fileHandle, &fileSize) || fileSize.QuadPart < 0)
    {
        return false;
    }

    *size = static_cast<uint64_t>(fileSize.QuadPart);
    return true;
}

void* VMToOSInterface::AllocateMemory(void* address, size_t size, MemoryProtection protection, bool)
{
    DWORD nativeProtection;
    switch (protection)
    {
        case MemoryProtection::NoAccess:
            nativeProtection = PAGE_NOACCESS;
            break;
        case MemoryProtection::ReadOnly:
            nativeProtection = PAGE_READONLY;
            break;
        case MemoryProtection::ReadWrite:
            nativeProtection = PAGE_READWRITE;
            break;
        case MemoryProtection::WriteCopy:
            nativeProtection = PAGE_WRITECOPY;
            break;
        case MemoryProtection::Execute:
            nativeProtection = PAGE_EXECUTE;
            break;
        case MemoryProtection::ExecuteRead:
            nativeProtection = PAGE_EXECUTE_READ;
            break;
        case MemoryProtection::ExecuteReadWrite:
            nativeProtection = PAGE_EXECUTE_READWRITE;
            break;
        default:
            assert(!"Unknown memory protection");
            nativeProtection = PAGE_NOACCESS;
            break;
    }

    return VirtualAlloc(address, size, MEM_RESERVE | MEM_COMMIT, nativeProtection);
}

void* VMToOSInterface::AlignedAllocate(size_t alignment, size_t size)
{
    return _aligned_malloc(size, alignment);
}

void VMToOSInterface::AlignedFree(void *memblock)
{
    _aligned_free(memblock);
}
