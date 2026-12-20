# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

.def @feat.00; .scl 3; .type 0; .endef
.set @feat.00, 0x801
.text
.extern _Win95EmulationFaultHandler
.p2align 4
.def _Win95EmulationGuardHandler; .scl 3; .type 32; .endef
.safeseh _Win95EmulationGuardHandler
_Win95EmulationGuardHandler:
    jmp _Win95EmulationFaultHandler

# int GuardedCall(int (__cdecl *callback)(void*), void *argument, EXCEPTION_RECORD *fault)
# Return -1 after an AV in this integer-only emulator, or the callback's result.
# No C++ frames, heap allocation, or managed calls may occur inside the callback.
.p2align 4
.def _Win95GuardedCall; .scl 2; .type 32; .endef
.globl _Win95GuardedCall
_Win95GuardedCall:
    pushl %ebp
    movl %esp, %ebp
    pushl %ebx
    pushl %esi
    pushl %edi
    pushl $fault_resume
    pushl 16(%ebp)
    pushl $_Win95EmulationGuardHandler
    pushl %fs:0
    movl %esp, %fs:0
    pushl 12(%ebp)
    calll *8(%ebp)
    addl $4, %esp
    jmp restore
fault_resume:
    movl $-1, %eax
restore:
    popl %edx
    movl %edx, %fs:0
    addl $12, %esp
    popl %edi
    popl %esi
    popl %ebx
    popl %ebp
    retl
.section .gfids$y,"dr"
.symidx _Win95EmulationGuardHandler
