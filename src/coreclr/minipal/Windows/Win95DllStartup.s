# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

.def @feat.00
    .scl 3
    .type 0
.endef
.set @feat.00, 0x801
.text
.extern __imp__Win95ExceptionHandler
.extern __imp__Win95Initialize
.extern _CoreCLRLegacyUseSoftwareXmmState
.extern __DllMainCRTStartup@12
.extern _Win95InvokeTlsCallbacks@12
.safeseh _Win95LocalHandler
_Win95LocalHandler:
    jmpl *__imp__Win95ExceptionHandler
.p2align 4
.def _Win95DllStartup@12; .scl 2; .type 32; .endef
.globl _Win95DllStartup@12
_Win95DllStartup@12:
    pushl %ebp
    movl %esp, %ebp
    calll *__imp__Win95Initialize
    movl %eax, _CoreCLRLegacyUseSoftwareXmmState
    testl %eax, %eax
    jz plain_entry
    pushl $_Win95LocalHandler
    pushl %fs:0
    movl %esp, %fs:0
    pushl 16(%ebp)
    pushl 12(%ebp)
    pushl 8(%ebp)
    calll _Win95InvokeTlsCallbacks@12
    pushl 16(%ebp)
    pushl 12(%ebp)
    pushl 8(%ebp)
    calll __DllMainCRTStartup@12
    popl %edx
    movl %edx, %fs:0
    addl $4, %esp
    jmp entry_done
plain_entry:
    # Win98 also omits TLS callbacks, but does not need the Win95 SSE frame.
    pushl 16(%ebp)
    pushl 12(%ebp)
    pushl 8(%ebp)
    calll _Win95InvokeTlsCallbacks@12
    pushl 16(%ebp)
    pushl 12(%ebp)
    pushl 8(%ebp)
    calll __DllMainCRTStartup@12
entry_done:
    movl %ebp, %esp
    popl %ebp
    retl $12

.section .gfids$y,"dr"
.symidx _Win95DllStartup@12
