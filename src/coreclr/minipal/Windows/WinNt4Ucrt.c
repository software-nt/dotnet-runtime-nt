// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include <stdlib.h>
#include <malloc.h>

// CoreCLR already uses a static CRT. Supply the same allocator implementation
// for NativeMemory P/Invokes on systems that cannot install the Universal CRT.
// Allocate and free through this facade as a pair; do not mix CRT heaps.
void *__cdecl WinNt4Malloc(size_t size) { return malloc(size); }
void *__cdecl WinNt4Calloc(size_t count, size_t size) { return calloc(count, size); }
void *__cdecl WinNt4Realloc(void *pointer, size_t size) { return realloc(pointer, size); }
void __cdecl WinNt4Free(void *pointer) { free(pointer); }
void *__cdecl WinNt4AlignedMalloc(size_t size, size_t alignment) { return _aligned_malloc(size, alignment); }
void *__cdecl WinNt4AlignedRealloc(void *pointer, size_t size, size_t alignment) { return _aligned_realloc(pointer, size, alignment); }
void __cdecl WinNt4AlignedFree(void *pointer) { _aligned_free(pointer); }
