/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* Original call site enters with (rdi=dcb,rsi=handle,rdx=index,rcx=mode,
 * %r8=arg) and RBX holding the game render context. Forward RBX as arg 1.
 * The game's call resumes at 0x8522140 after this function returns.
 */
.section .text.entry,"ax",@progbits
.globl md_hook
.type md_hook,@function
md_hook:
    pushq %rbp
    movq %rsp,%rbp
    pushq %rbx
    subq $8,%rsp
    movq %r8,%r9
    movq %rcx,%r8
    movq %rdx,%rcx
    movq %rsi,%rdx
    movq %rdi,%rsi
    movq %rbx,%rdi
    callq md_hook_impl
    addq $8,%rsp
    popq %rbx
    popq %rbp
    retq
.size md_hook,.-md_hook
