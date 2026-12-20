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
.extern _wmainCRTStartup
.safeseh _Win95LocalHandler
_Win95LocalHandler:
    jmpl *__imp__Win95ExceptionHandler
.p2align 4
.def _Win95ExeStartup; .scl 2; .type 32; .endef
.globl _Win95ExeStartup
_Win95ExeStartup:
    calll *__imp__Win95Initialize
    testl %eax, %eax
    jz plain_start
    pushl $_Win95LocalHandler
    pushl %fs:0
    movl %esp, %fs:0
    calll _wmainCRTStartup
    popl %edx
    movl %edx, %fs:0
    addl $4, %esp
    retl
plain_start:
    jmp _wmainCRTStartup


.section .gfids$y,"dr"
.symidx _Win95ExeStartup
