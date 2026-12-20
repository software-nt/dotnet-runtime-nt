# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

.def @feat.00; .scl 3; .type 0; .endef
.set @feat.00, 0x801
.text
.extern __imp__Win95TryEmulate
.extern __imp__Win95ExceptionHandler
.extern ___Win95RealCxxFrameHandler3
.p2align 4
.def _Win95CxxLocalHandler; .scl 3; .type 32; .endef
.safeseh _Win95CxxLocalHandler
_Win95CxxLocalHandler:
    jmpl *__imp__Win95ExceptionHandler
.p2align 4
.def ___CxxFrameHandler3; .scl 2; .type 32; .endef
.globl ___CxxFrameHandler3
.safeseh ___CxxFrameHandler3
___CxxFrameHandler3:
    # MSVC x86 passes FuncInfo in EAX as well as the four SEH stack arguments.
    # Preserve that private ABI while checking software-XMM faults first.
    pushfl
    pushal
    pushl 48(%esp)
    pushl 44(%esp)
    calll *__imp__Win95TryEmulate
    addl $8, %esp
    testl %eax, %eax
    jnz handled
    popal
    popfl
    # The original personality also contains fixed SSE2 instructions. Protect
    # those while it processes a genuine exception, before normal unwinding.
    pushl %ebp
    movl %esp, %ebp
    pushl $_Win95CxxLocalHandler
    pushl %fs:0
    movl %esp, %fs:0
    pushl 20(%ebp)
    pushl 16(%ebp)
    pushl 12(%ebp)
    pushl 8(%ebp)
    calll ___Win95RealCxxFrameHandler3
    addl $16, %esp
    popl %edx
    movl %edx, %fs:0
    addl $4, %esp
    movl %ebp, %esp
    popl %ebp
    retl
handled:
    popal
    popfl
    xorl %eax, %eax
    retl
.section .gfids$y,"dr"
.symidx ___CxxFrameHandler3
.symidx _Win95CxxLocalHandler
